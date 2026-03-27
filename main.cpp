/**
 * main.cpp — demo entry point
 * Build via CMake (see CMakeLists.txt)
 */
#include "rtos_scheduler.h"

int main() {
    std::cout << "========================================\n";
    std::cout << "   RTOS Preemptive Scheduler Simulator  \n";
    std::cout << "   Tick = " << TICK_MS << "ms | Sim = 30 ticks\n";
    std::cout << "========================================\n\n";

    RTOSScheduler sched;

    sched.addTask("SensorRd",  9, 1, 5,  4,  0,
        [](int t){ std::cout << "  >> SensorRd: ADC read @ tick " << t << "\n"; });
    sched.addTask("CtrlLoop",  6, 2, 8,  6,  0,
        [](int t){ std::cout << "  >> CtrlLoop: PID update @ tick " << t << "\n"; });
    sched.addTask("Telemetry", 4, 3, 10, 8,  0,
        [](int t){ std::cout << "  >> Telemetry: TX packet @ tick " << t << "\n"; });
    sched.addTask("Logger",    2, 2, 15, 12, 0,
        [](int t){ std::cout << "  >> Logger: flash write @ tick " << t << "\n"; });
    sched.addTask("IRQHndlr", 10, 1, 0,  2,  7,
        [](int t){ std::cout << "  >> IRQHndlr: interrupt @ tick " << t << "\n"; });

    sched.run(30);
    return 0;
}
