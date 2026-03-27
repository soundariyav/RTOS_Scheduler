/**
 * rtos_scheduler.h
 * Testable RTOS Scheduler — core logic exposed via header
 */
#pragma once

#include <iostream>
#include <vector>
#include <thread>
#include <mutex>
#include <chrono>
#include <functional>
#include <atomic>
#include <iomanip>
#include <sstream>
#include <algorithm>

constexpr int TICK_MS      = 100;
constexpr int MAX_PRIORITY = 10;

enum class TaskState {
    READY, RUNNING, BLOCKED, SUSPENDED, TERMINATED
};

inline std::string stateStr(TaskState s) {
    switch (s) {
        case TaskState::READY:      return "READY";
        case TaskState::RUNNING:    return "RUNNING";
        case TaskState::BLOCKED:    return "BLOCKED";
        case TaskState::SUSPENDED:  return "SUSPENDED";
        case TaskState::TERMINATED: return "TERMINATED";
    }
    return "UNKNOWN";
}

struct TCB {
    int         id;
    std::string name;
    int         priority;
    TaskState   state;
    int         period;
    int         execTime;
    int         deadline;
    int         remainingTime;
    int         nextActivation;
    int         absoluteDeadline;
    int         completedJobs;
    int         missedDeadlines;
    int         totalWaitTicks;
    int         readyAtTick;
    std::function<void(int)> work;

    bool isPeriodic() const { return period > 0; }
};

class RTOSScheduler {
public:
    RTOSScheduler() : currentTick(0), running(false), runningTaskId(-1) {}

    int addTask(const std::string& name, int priority, int execTime,
                int period, int deadline, int firstActivation,
                std::function<void(int)> work = nullptr) {
        TCB tcb;
        tcb.id               = nextId++;
        tcb.name             = name;
        tcb.priority         = std::clamp(priority, 1, MAX_PRIORITY);
        tcb.state            = TaskState::SUSPENDED;
        tcb.period           = period;
        tcb.execTime         = execTime;
        tcb.deadline         = deadline;
        tcb.remainingTime    = 0;
        tcb.nextActivation   = firstActivation;
        tcb.absoluteDeadline = firstActivation + deadline;
        tcb.completedJobs    = 0;
        tcb.missedDeadlines  = 0;
        tcb.totalWaitTicks   = 0;
        tcb.readyAtTick      = 0;
        tcb.work             = std::move(work);
        tasks.push_back(std::move(tcb));
        return tcb.id;
    }

    // Run for a fixed number of ticks (no wall-clock sleep — for testing)
    void runTicks(int ticks) {
        for (currentTick = 0; currentTick <= ticks; ++currentTick) {
            activateTasks();
            checkDeadlines();
            schedule();
            executeTick();
        }
    }

    // Run with wall-clock pacing (for main demo)
    void run(int simTicks) {
        for (currentTick = 0; currentTick <= simTicks; ++currentTick) {
            auto start = std::chrono::steady_clock::now();
            activateTasks();
            checkDeadlines();
            schedule();
            executeTick();
            auto elapsed = std::chrono::steady_clock::now() - start;
            auto sleepMs = std::chrono::milliseconds(TICK_MS) - elapsed;
            if (sleepMs > std::chrono::milliseconds(0))
                std::this_thread::sleep_for(sleepMs);
        }
        printStats();
    }

    // ── Accessors for tests ──────────────────────
    const TCB* getTask(int id) const {
        for (auto& t : tasks)
            if (t.id == id) return &t;
        return nullptr;
    }

    const TCB* getTaskByName(const std::string& name) const {
        for (auto& t : tasks)
            if (t.name == name) return &t;
        return nullptr;
    }

    int getRunningTaskId()  const { return runningTaskId; }
    int getCurrentTick()    const { return currentTick;   }

    // Expose preemption event log for assertions
    struct PreemptEvent {
        int tick;
        std::string preempted;
        std::string preemptedBy;
    };
    const std::vector<PreemptEvent>& getPreemptLog() const { return preemptLog; }

private:
    void activateTasks() {
        for (auto& t : tasks) {
            if (t.state == TaskState::TERMINATED) continue;
            if (currentTick == t.nextActivation &&
                (t.state == TaskState::SUSPENDED || t.isPeriodic())) {
                t.state            = TaskState::READY;
                t.remainingTime    = t.execTime;
                t.absoluteDeadline = currentTick + t.deadline;
                t.readyAtTick      = currentTick;
            }
        }
    }

    void checkDeadlines() {
        for (auto& t : tasks) {
            if (t.state == TaskState::TERMINATED) continue;
            if ((t.state == TaskState::READY ||
                 t.state == TaskState::RUNNING ||
                 t.state == TaskState::BLOCKED) &&
                currentTick > t.absoluteDeadline &&
                t.remainingTime > 0) {
                t.missedDeadlines++;
            }
        }
    }

    void schedule() {
        TCB* next = nullptr;
        for (auto& t : tasks) {
            if (t.state != TaskState::READY) continue;
            if (!next || t.priority > next->priority) next = &t;
        }

        if (runningTaskId != -1) {
            TCB* cur = findTask(runningTaskId);
            if (cur && cur->state == TaskState::RUNNING) {
                if (next && next->priority > cur->priority) {
                    // Preempt
                    preemptLog.push_back({currentTick, cur->name, next->name});
                    cur->state       = TaskState::READY;
                    cur->readyAtTick = currentTick;
                    runningTaskId    = next->id;
                    next->state      = TaskState::RUNNING;
                    next->totalWaitTicks += (currentTick - next->readyAtTick);
                }
                return;
            }
        }

        if (next) {
            runningTaskId        = next->id;
            next->state          = TaskState::RUNNING;
            next->totalWaitTicks += (currentTick - next->readyAtTick);
        } else {
            TCB* cur = findTask(runningTaskId);
            if (!cur || cur->state != TaskState::RUNNING)
                runningTaskId = -1;
        }
    }

    void executeTick() {
        if (runningTaskId == -1) return;
        TCB* t = findTask(runningTaskId);
        if (!t || t->state != TaskState::RUNNING) return;
        if (t->work) t->work(currentTick);
        t->remainingTime--;
        if (t->remainingTime <= 0) {
            t->completedJobs++;
            if (t->isPeriodic()) {
                t->nextActivation = currentTick + t->period;
                t->state          = TaskState::SUSPENDED;
            } else {
                t->state = TaskState::TERMINATED;
            }
            runningTaskId = -1;
        }
    }

    TCB* findTask(int id) {
        for (auto& t : tasks)
            if (t.id == id) return &t;
        return nullptr;
    }

    void printStats() {
        std::cout << "\n╔══════════════════════════════════════════════════════════════╗\n";
        std::cout <<   "║               SIMULATION STATISTICS                         ║\n";
        std::cout <<   "╠══════════╦═══════════╦══════════╦══════════════╦════════════╣\n";
        std::cout <<   "║ Task     ║ Priority  ║ Jobs Done║ Missed DLs   ║ Avg Wait   ║\n";
        std::cout <<   "╠══════════╬═══════════╬══════════╬══════════════╬════════════╣\n";
        for (const auto& t : tasks) {
            double avg = t.completedJobs > 0
                ? (double)t.totalWaitTicks / t.completedJobs : 0.0;
            std::cout << "║ " << std::left  << std::setw(8)  << t.name
                      << " ║ " << std::right << std::setw(9)  << t.priority
                      << " ║ " << std::right << std::setw(8)  << t.completedJobs
                      << " ║ " << std::right << std::setw(12) << t.missedDeadlines
                      << " ║ " << std::right << std::setw(8)  << std::fixed
                      << std::setprecision(1) << avg << " t ║\n";
        }
        std::cout << "╚══════════╩═══════════╩══════════╩══════════════╩════════════╝\n";
    }

    std::vector<TCB>          tasks;
    int                       currentTick;
    bool                      running;
    int                       runningTaskId;
    int                       nextId = 0;
    std::vector<PreemptEvent> preemptLog;
};
