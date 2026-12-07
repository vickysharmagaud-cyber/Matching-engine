cmake_minimum_required(VERSION 3.20)
project(high_performance_matching_engine VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)  # benchmarks need optimisation
endif()

option(ME_BUILD_TESTS       "Build unit tests (GoogleTest)"          ON)
option(ME_BUILD_BENCHMARKS  "Build benchmarks (Google Benchmark)"    ON)
option(ME_ENABLE_SANITIZERS "Enable ASan + UBSan (Debug testing)"    OFF)

find_package(Threads REQUIRED)

# ---- Core library -------------------------------------------------------------------------
add_library(matching_engine STATIC
  src/OrderBook.cpp
  src/MatchingEngine.cpp
  src/Trade.cpp)
target_include_directories(matching_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(matching_engine PUBLIC Threads::Threads)

if(MSVC)
  target_compile_options(matching_engine PRIVATE /W4)
else()
  target_compile_options(matching_engine PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion)
  if(ME_ENABLE_SANITIZERS)
    target_compile_options(matching_engine PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(matching_engine PUBLIC -fsanitize=address,undefined)
  endif()
endif()

# ---- Demo executable ----------------------------------------------------------------------
add_executable(matching_engine_demo src/main.cpp)
target_link_libraries(matching_engine_demo PRIVATE matching_engine)

# ---- Tests --------------------------------------------------------------------------------
if(ME_BUILD_TESTS)
  enable_testing()
  find_package(GTest QUIET)
  if(NOT GTest_FOUND)
    include(FetchContent)
    FetchContent_Declare(googletest
      GIT_REPOSITORY https://github.com/google/googletest.git
      GIT_TAG v1.14.0)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)
  endif()

  add_executable(matching_tests
    tests/test_order.cpp
    tests/test_matching.cpp
    tests/test_cancellation.cpp)
  target_link_libraries(matching_tests PRIVATE matching_engine GTest::gtest_main)

  include(GoogleTest)
  gtest_discover_tests(matching_tests)
endif()

# ---- Benchmarks ---------------------------------------------------------------------------
if(ME_BUILD_BENCHMARKS)
  find_package(benchmark QUIET)
  if(NOT benchmark_FOUND)
    include(FetchContent)
    set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
    set(BENCHMARK_ENABLE_GTEST_TESTS OFF CACHE BOOL "" FORCE)
    set(BENCHMARK_INSTALL_DOCS OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(googlebenchmark
      GIT_REPOSITORY https://github.com/google/benchmark.git
      GIT_TAG v1.8.3)
    FetchContent_MakeAvailable(googlebenchmark)
  endif()

  add_executable(matching_benchmark benchmarks/benchmark.cpp)
  target_include_directories(matching_benchmark PRIVATE benchmarks)
  target_link_libraries(matching_benchmark PRIVATE matching_engine benchmark::benchmark)

  # Dependency-free latency percentile report (avg / median / p95 / p99).
  add_executable(latency_report benchmarks/latency_report.cpp)
  target_include_directories(latency_report PRIVATE benchmarks)
  target_link_libraries(latency_report PRIVATE matching_engine)
endif()
