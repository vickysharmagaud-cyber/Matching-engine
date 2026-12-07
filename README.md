# High-Performance Limit Order Book & Matching Engine

A C++20 simulated stock-exchange matching engine: it accepts buy/sell/cancel/modify orders, matches
them by **price-time priority**, maintains a live order book, executes trades, and ships with unit
tests plus reproducible latency and throughput benchmarks.

## Features

* Limit order book with price-time priority matching
* Cancel and modify (in-place size reduction keeps priority; price/size-increase is cancel/replace)
* Order validation and duplicate-ID protection
* Trade log, trade callback and engine statistics
* Deterministic single-threaded core + multi-producer ingestion queue (`AsyncMatchingEngine`)
* 43 unit tests (GoogleTest), including a randomised "book never crosses" invariant and a
  multi-threaded ingestion test
* Reproducible benchmarks: Google Benchmark micro-benchmarks and a p50/p95/p99 latency report

## Worked example

| Order | Type | Price | Qty |
|-------|------|-------|-----|
| A | Buy  | $100 | 10 |
| B | Buy  | $99  | 5  |
| C | Sell | $100 | 6  |
| D | Sell | $101 | 8  |

C arrives and matches A: a trade of 6 @ $100 executes, and A keeps 4 shares at the top of the book.

```
$ ./build/matching_engine_demo
TRADE #1: buy=1 sell=3 qty=6 @ $100.00
----------- ORDER BOOK -----------
  ASK     $101.00  qty        8  (1 orders)
  -------- spread --------
  BID     $100.00  qty        4  (1 orders)
  BID      $99.00  qty        5  (1 orders)
```

## Build and run

Requirements: a C++20 compiler (GCC 11+, Clang 14+, MSVC 19.30+) and CMake 3.20+. GoogleTest and Google
Benchmark are found on the system or downloaded automatically with `FetchContent` (needs internet on the
first configure).

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j

ctest --test-dir build --output-on-failure     # unit tests
./build/matching_engine_demo                   # worked example
./build/matching_engine_demo examples/sample_session.txt   # replay a command file
```

Useful CMake options: `-DME_BUILD_TESTS=OFF`, `-DME_BUILD_BENCHMARKS=OFF`,
`-DME_ENABLE_SANITIZERS=ON` (use with `-DCMAKE_BUILD_TYPE=Debug`).

### Command file format

```
BUY    <id> <price> <qty>
SELL   <id> <price> <qty>
CANCEL <id>
MODIFY <id> <newPrice> <newRemainingQty>
BOOK
```

## Benchmarks

```bash
./build/latency_report 1000000 42       # avg / median / p95 / p99 / p99.9 / max + ops/sec
./build/matching_benchmark              # Google Benchmark micro-benchmarks
./build/matching_benchmark --benchmark_format=json > results.json
```

The workload is generated from a fixed seed, so every run processes identical input.
See `docs/architecture.md` for methodology and caveats.

### Results

> Run the benchmarks on your own machine and paste the real output here. Do not publish numbers you
> did not measure.

| Metric | Value |
|--------|-------|
| CPU / OS / compiler / flags | _fill in_ |
| Operations | 1,000,000 (seed 42) |
| Throughput (ops/sec) | _fill in_ |
| Latency avg / median | _fill in_ |
| Latency p95 / p99 / p99.9 | _fill in_ |

## Project structure

```
include/   Order.h  Trade.h  OrderBook.h  MatchingEngine.h
src/       main.cpp  OrderBook.cpp  MatchingEngine.cpp  Trade.cpp
tests/     test_order.cpp  test_matching.cpp  test_cancellation.cpp
benchmarks/ benchmark.cpp  latency_report.cpp  workload.h
docs/      architecture.md
examples/  sample_session.txt
```

## Design notes

* Prices are integer ticks ($0.01), never floating point.
* The matching core is deliberately single-threaded and deterministic. Concurrency lives at the
  ingestion edge (many producers, one matching thread).
* Data structures: `std::map` (price levels) + `std::list` (FIFO per level) + `std::unordered_map`
  (O(1) order lookup/cancel) + `std::vector` (trade history) + `std::queue` (incoming commands).

## Roadmap ideas

Market / IOC / FOK orders, pooled allocator or flat price ladder, lock-free ingestion queue,
self-trade prevention, event journaling and replay, memory-usage comparison between book
implementations.

## License

MIT, see [LICENSE](LICENSE).
