/**
 * tests/rtos_test.cpp
 * GTest suite — Preemption Logic & Deadline Miss Detection
 */
#include <gtest/gtest.h>
#include "../rtos_scheduler.h"

// ─────────────────────────────────────────────
//  Fixture — fresh scheduler per test
// ─────────────────────────────────────────────
class RTOSTest : public ::testing::Test {
protected:
    RTOSScheduler sched;
};

// ═════════════════════════════════════════════
//  PREEMPTION LOGIC
// ═════════════════════════════════════════════

// A high-priority task arriving while a low-priority task is running
// must immediately preempt it.
TEST_F(RTOSTest, HighPriorityPreemptsLow) {
    // LowTask: starts at tick 0, needs 10 ticks (long job)
    // HighTask: starts at tick 3, needs 1 tick
    sched.addTask("LowTask",  2, 10, 0, 20, 0);
    sched.addTask("HighTask", 8,  1, 0, 5,  3);

    sched.runTicks(10);

    const auto& log = sched.getPreemptLog();
    ASSERT_FALSE(log.empty()) << "Expected at least one preemption event";

    // First preemption should be LowTask preempted by HighTask at tick 3
    EXPECT_EQ(log[0].tick,        3);
    EXPECT_EQ(log[0].preempted,   "LowTask");
    EXPECT_EQ(log[0].preemptedBy, "HighTask");
}

// After HighTask completes, LowTask must resume (not re-start)
TEST_F(RTOSTest, PreemptedTaskResumesAfterHighCompletes) {
    sched.addTask("LowTask",  2, 5, 0, 20, 0);  // needs 5 ticks
    sched.addTask("HighTask", 8, 2, 0, 5,  2);  // arrives tick 2, needs 2 ticks

    // Tick timeline:
    // T0-T1: LowTask runs (2 ticks consumed)
    // T2-T3: HighTask preempts, runs 2 ticks, completes
    // T4-T6: LowTask resumes with 3 remaining ticks
    sched.runTicks(10);

    const auto* low = sched.getTaskByName("LowTask");
    ASSERT_NE(low, nullptr);
    EXPECT_EQ(low->completedJobs, 1) << "LowTask should complete after resuming";
    EXPECT_EQ(low->state, TaskState::TERMINATED);
}

// Same-priority tasks should NOT preempt each other (non-preemptive among equals)
TEST_F(RTOSTest, EqualPriorityNoPreemption) {
    sched.addTask("TaskA", 5, 4, 0, 10, 0);
    sched.addTask("TaskB", 5, 4, 0, 10, 0); // same priority, same start

    sched.runTicks(10);

    const auto& log = sched.getPreemptLog();
    EXPECT_TRUE(log.empty()) << "Equal-priority tasks must not preempt each other";
}

// Preemption count should match the number of times higher-priority
// periodic task interrupts a lower one
TEST_F(RTOSTest, PeriodicHighPriorityPreemptsMultipleTimes) {
    // SlowTask: period=20, exec=8 — runs a long job every 20 ticks
    // FastTask: period=5,  exec=1 — fires every 5 ticks, high priority
    sched.addTask("SlowTask", 3, 8, 20, 15, 0);
    sched.addTask("FastTask", 9, 1,  5,  4, 0);

    sched.runTicks(20);

    const auto& log = sched.getPreemptLog();
    // FastTask fires at ticks 5, 10, 15 while SlowTask is running → 3 preemptions
    EXPECT_GE(log.size(), 3u) << "FastTask should preempt SlowTask at least 3 times";
    for (auto& e : log) {
        EXPECT_EQ(e.preempted,   "SlowTask");
        EXPECT_EQ(e.preemptedBy, "FastTask");
    }
}

// Highest-priority task (IRQ-style) must have zero wait time
TEST_F(RTOSTest, HighestPriorityZeroWait) {
    sched.addTask("BgTask",   1, 5, 0, 20, 0);  // low prio, hogs CPU
    sched.addTask("IRQTask", 10, 1, 0,  3, 2);  // fires at tick 2

    sched.runTicks(10);

    const auto* irq = sched.getTaskByName("IRQTask");
    ASSERT_NE(irq, nullptr);
    EXPECT_EQ(irq->totalWaitTicks, 0) << "IRQ-priority task should never wait";
    EXPECT_EQ(irq->completedJobs,  1);
}

// ═════════════════════════════════════════════
//  DEADLINE MISS DETECTION
// ═════════════════════════════════════════════

// A task that cannot run due to a higher-priority task monopolizing
// the CPU past its deadline must register a missed deadline.
TEST_F(RTOSTest, DeadlineMissWhenStarved) {
    // HogTask: prio=9, exec=10 ticks — monopolizes CPU
    // VictimTask: prio=2, deadline=3 ticks — impossible to meet
    sched.addTask("HogTask",    9, 10, 0, 20, 0);
    sched.addTask("VictimTask", 2,  2, 0,  3, 0);

    sched.runTicks(15);

    const auto* victim = sched.getTaskByName("VictimTask");
    ASSERT_NE(victim, nullptr);
    EXPECT_GT(victim->missedDeadlines, 0)
        << "VictimTask should miss its deadline due to starvation";
}

// A task that completes well within its deadline must have zero misses.
TEST_F(RTOSTest, NoDeadlineMissWhenSufficientTime) {
    // Single task, generous deadline — should always complete in time
    sched.addTask("EasyTask", 5, 2, 10, 8, 0);

    sched.runTicks(30);

    const auto* t = sched.getTaskByName("EasyTask");
    ASSERT_NE(t, nullptr);
    EXPECT_EQ(t->missedDeadlines, 0);
    EXPECT_GE(t->completedJobs,   2) << "Should complete multiple periodic jobs";
}

// Deadline is exactly equal to execution time — tight but feasible
// when no contention exists.
TEST_F(RTOSTest, TightDeadlineNoContention) {
    // exec=3, deadline=3 — must finish exactly at deadline each period
    sched.addTask("TightTask", 5, 3, 10, 3, 0);

    sched.runTicks(30);

    const auto* t = sched.getTaskByName("TightTask");
    ASSERT_NE(t, nullptr);
    EXPECT_EQ(t->missedDeadlines, 0)
        << "Tight deadline with no contention must still be met";
}

// Two tasks with same deadline — higher priority one must meet it,
// lower priority one may miss if exec times don't fit.
TEST_F(RTOSTest, DeadlineMissOnlyForLowerPriorityUnderContention) {
    // Both start at tick 0, deadline=4
    // HighTask: prio=8, exec=3 → finishes tick 3 ✓
    // LowTask:  prio=2, exec=3 → can only start at tick 3, finishes tick 6 → MISS
    sched.addTask("HighTask", 8, 3, 0, 4, 0);
    sched.addTask("LowTask",  2, 3, 0, 4, 0);

    sched.runTicks(10);

    const auto* hi  = sched.getTaskByName("HighTask");
    const auto* lo  = sched.getTaskByName("LowTask");
    ASSERT_NE(hi, nullptr);
    ASSERT_NE(lo, nullptr);

    EXPECT_EQ(hi->missedDeadlines, 0) << "HighTask must meet its deadline";
    EXPECT_GT(lo->missedDeadlines, 0) << "LowTask must miss due to priority inversion";
}

// Aperiodic task with very tight deadline arriving late must miss it.
TEST_F(RTOSTest, AperiodicTaskMissesDeadlineIfCPUBusy) {
    sched.addTask("Hog",      9, 8, 0, 20, 0);   // monopolizes from tick 0
    sched.addTask("LateIRQ",  3, 1, 0,  2, 5);   // arrives tick 5, deadline=2

    sched.runTicks(15);

    const auto* irq = sched.getTaskByName("LateIRQ");
    ASSERT_NE(irq, nullptr);
    EXPECT_GT(irq->missedDeadlines, 0)
        << "Aperiodic task must miss deadline when CPU is busy with higher-prio task";
}
