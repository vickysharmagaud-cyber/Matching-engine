# Architecture

## Overview

```
Order Input  (Buy / Sell / Cancel / Modify)
     |
     v
Validation   (id != 0, price > 0, qty > 0, no duplicate live id)
     |
     v
MatchingEngine  -- price-time priority matching, assigns sequence numbers
     |                 \
     v                  v
OrderBook (bids)    OrderBook (asks)
     |
     v
Trade execution & reporting (trade log, callback, EngineStats)
     |
     v
Benchmarks (latency percentiles, throughput)
```

For concurrent ingestion, `AsyncMatchingEngine` sits in front: many producers push commands onto a
mutex-protected `std::queue`; a single worker thread pops them in order and feeds the
single-threaded `MatchingEngine`.

## Components

| File | Responsibility |
|------|----------------|
| `include/Order.h` | `Order`, `Side`, `RejectReason`, validation, price helpers |
| `include/Trade.h`, `src/Trade.cpp` | `Trade` record and formatting |
| `include/OrderBook.h`, `src/OrderBook.cpp` | Two-sided book; no matching logic |
| `include/MatchingEngine.h`, `src/MatchingEngine.cpp` | Matching, cancel, modify, stats, async wrapper |
| `src/main.cpp` | Demo and text-command replay tool |

## Data structures and complexity

Let *L* be the number of price levels on a side and *n* the orders at a level.

| Structure | Used for | Notes |
|-----------|----------|-------|
| `std::map<Price, std::list<Order>>` (bids: `std::greater`) | Sorted price levels, FIFO queue per level | Best price is `begin()`: O(1). Inserting a *new* level: O(log L). |
| `std::list<Order>` | FIFO order queue at a level | Append O(1); erase via iterator O(1); iterators stay valid across other inserts/erases. |
| `std::unordered_map<OrderId, Locator>` | Order lookup | `Locator` holds side, price and the list iterator, so cancel is O(1) average + O(log L) only when the level becomes empty and is erased. |
| `std::vector<Trade>` | Trade history | Can be disabled (`EngineConfig::recordTrades = false`) for huge runs. |
| `std::queue<Command>` | Incoming commands (async path) | Guarded by `std::mutex` + `std::condition_variable`. |

Matching an incoming order costs O(k + log L) where *k* is the number of resting orders it
trades against.

## Matching rules

1. **Price priority**: an incoming buy matches the lowest ask first; an incoming sell matches the
   highest bid first.
2. **Time priority**: within a price level, the oldest order (lowest sequence) matches first.
3. A buy crosses when `buyPrice >= bestAsk`; a sell crosses when `sellPrice <= bestBid`.
4. **Trade price = the resting order's price.** The aggressor receives any price improvement.
5. Any unfilled remainder of the incoming order rests in the book (limit-order semantics).
6. Empty price levels are erased immediately, so `bestBid()`/`bestAsk()` are always real.
7. The book is never crossed after an order is processed (checked by a randomised test).

## Cancel and modify

* `cancel(id)`: O(1) lookup, remove from queue; fails for unknown, filled, or already-cancelled ids.
* `modify(id, newPrice, newQty)`, where `newQty` is the **new remaining quantity**:
  * same price **and** smaller quantity: reduced in place, **keeps time priority**;
  * any other change: cancel/replace. The order gets a fresh sequence number (**loses priority**)
    and may match immediately if the new price crosses.

## Design decisions

* **Integer prices** (ticks of $0.01). Floating point is unsafe for equality and ordering of prices.
* **Single-threaded deterministic core.** Replaying the same command sequence always yields
  identical trades. Threads are added only at the ingestion edge. Putting locks inside the book
  would add contention on the hot path without making matching faster.
* **Multi-producer, single-consumer** with batch draining: the worker swaps the whole queue out under
  one lock acquisition, so the lock is taken once per batch rather than once per order.
  Determinism is relative to queue order: if two producers race, the queue order (and thus the
  trade sequence) can differ between runs. Per-producer order is always preserved.
* **No dependencies** beyond the STL in the library; GoogleTest / Google Benchmark are only used by
  tests and benchmarks.

## Known limitations / next steps

* Limit orders only (no market, IOC, FOK, stop or post-only orders).
* `std::list` allocates per order. A pooled allocator or intrusive list would reduce allocation
  overhead and improve cache behaviour. The map could be replaced by a flat/array-indexed price
  ladder for bounded price ranges. Both are natural "compare data structures" experiments
  (Phase 9).
* The async queue is a mutex-based `std::queue`. A lock-free SPSC/MPSC ring buffer is a possible
  upgrade; measure before assuming it wins.
* No self-trade prevention, no persistence or journaling.

## Benchmark methodology

* **Workload**: `benchmarks/workload.h` generates a deterministic mix from a fixed seed
  (default 42): 70% new limit orders (prices ~ Normal(mid=$100.00, sd=25 ticks), qty 1-100,
  50/50 sides), 20% cancels, 10% modifies. Cancels/modifies target random earlier ids; many refer to
  already-filled orders and are rejected, as happens in real feeds.
* **Latency** (`latency_report`): each operation is timed with `std::chrono::steady_clock`. The two clock
  reads add overhead (tens of ns) to every sample. Reports average, median, p95, p99, p99.9 and max.
* **Throughput**: measured in a separate pass with no per-operation timing.
* **Micro-benchmarks** (`matching_benchmark`, Google Benchmark): insert-only, 1:1 matching, cancel on a
  deep book, and the mixed workload.
* For trustworthy numbers: Release build, pin the process to a core, disable frequency scaling, close
  other applications, run several times and report the spread. Always record CPU model,
  compiler version and flags next to the numbers.
