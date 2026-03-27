cmake_minimum_required(VERSION 3.14)
project(rtos_scheduler)

set(CMAKE_CXX_STANDARD 17)

# ── Main executable ──────────────────────────
add_executable(rtos_scheduler main.cpp)
target_compile_options(rtos_scheduler PRIVATE -Wall -Wextra)
find_package(Threads REQUIRED)
target_link_libraries(rtos_scheduler Threads::Threads)

# ── GTest via FetchContent ───────────────────
include(FetchContent)
FetchContent_Declare(
  googletest
  URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
)
# Prevent GTest from overriding compiler/linker settings on Windows
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

# ── Test executable ──────────────────────────
enable_testing()

add_executable(rtos_tests tests/rtos_test.cpp)
target_link_libraries(rtos_tests GTest::gtest_main Threads::Threads)

include(GoogleTest)
gtest_discover_tests(rtos_tests)
