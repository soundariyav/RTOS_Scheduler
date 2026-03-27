# RTOS Task Scheduler Simulator

Preemptive priority-based RTOS scheduler implemented in C++17.
Models scheduling behavior of embedded SoC operating environments.

## Features
- Preemptive fixed-priority scheduling
- Periodic and aperiodic task support
- Task Control Block (TCB) lifecycle management
- Tick-based simulation engine
- Deadline miss detection
- GTest unit test suite

## Build & Run
```bash
mkdir build && cd build
cmake ..
cmake --build .
./rtos_scheduler       # run demo
./rtos_tests           # run tests
```

## Tech Stack
C++17 · POSIX Threads · CMake · GoogleTest