// Throughput micro-benchmarks (Google Benchmark).
//   ./build/benchmarks/matching_benchmark
//   ./build/benchmarks/matching_benchmark --benchmark_format=json > results.json
#include <benchmark/benchmark.h>

#include "MatchingEngine.h"
#include "workload.h"

using namespace me;

// Orders that never cross: measures pure book insertion cost.
static void BM_InsertNonCrossing(benchmark::State& state) {
    const auto n = static_cast<std::size_t>(state.range(0));
    for (auto _ : state) {
        state.PauseTiming();
        MatchingEngine e(EngineConfig{.recordTrades = false});
        state.ResumeTiming();
        for (std::size_t i = 0; i < n; ++i) {
            const bool isBuy = i & 1;
            // buys below 10000, sells at/above 10001 across 100 levels
            const Price p = isBuy ? 9999 - static_cast<Price>(i % 100) : 10001 + static_cast<Price>(i % 100);
            e.submit(Order(i + 1, isBuy ? Side::Buy : Side::Sell, p, 10));
        }
        benchmark::DoNotOptimize(e.book().orderCount());
    }
    state.SetItemsProcessed(state.iterations() * static_cast<std::int64_t>(n));
}
BENCHMARK(BM_InsertNonCrossing)->Arg(100'000)->Unit(benchmark::kMillisecond);

// Every incoming order matches exactly one resting order (1:1 trade ratio).
static void BM_MatchOneToOne(benchmark::State& state) {
    const auto n = static_cast<std::size_t>(state.range(0));
    for (auto _ : state) {
        state.PauseTiming();
        MatchingEngine e(EngineConfig{.recordTrades = false});
        for (std::size_t i = 0; i < n; ++i) e.submit(Order(i + 1, Side::Sell, 10000, 10));
        state.ResumeTiming();
        for (std::size_t i = 0; i < n; ++i) e.submit(Order(n + i + 1, Side::Buy, 10000, 10));
        benchmark::DoNotOptimize(e.stats().trades);
    }
    state.SetItemsProcessed(state.iterations() * static_cast<std::int64_t>(n));
}
BENCHMARK(BM_MatchOneToOne)->Arg(100'000)->Unit(benchmark::kMillisecond);

// Cancel cost with a deep book (O(1) via stored list iterator + hash lookup).
static void BM_Cancel(benchmark::State& state) {
    const auto n = static_cast<std::size_t>(state.range(0));
    for (auto _ : state) {
        state.PauseTiming();
        MatchingEngine e(EngineConfig{.recordTrades = false});
        for (std::size_t i = 0; i < n; ++i)
            e.submit(Order(i + 1, Side::Buy, 5000 + static_cast<Price>(i % 1000), 10));
        state.ResumeTiming();
        for (std::size_t i = 0; i < n; ++i) e.cancel(i + 1);
        benchmark::DoNotOptimize(e.book().orderCount());
    }
    state.SetItemsProcessed(state.iterations() * static_cast<std::int64_t>(n));
}
BENCHMARK(BM_Cancel)->Arg(100'000)->Unit(benchmark::kMillisecond);

// Realistic mixed flow: 70% new / 20% cancel / 10% modify from a fixed-seed generator.
static void BM_MixedWorkload(benchmark::State& state) {
    bench::WorkloadConfig cfg;
    cfg.numOps = static_cast<std::size_t>(state.range(0));
    const auto ops = bench::generateWorkload(cfg);  // generated once, outside the timed region
    for (auto _ : state) {
        state.PauseTiming();
        MatchingEngine e(EngineConfig{.recordTrades = false});
        state.ResumeTiming();
        for (const auto& op : ops) bench::apply(e, op);
        benchmark::DoNotOptimize(e.stats().trades);
    }
    state.SetItemsProcessed(state.iterations() * static_cast<std::int64_t>(ops.size()));
}
BENCHMARK(BM_MixedWorkload)->Arg(1'000'000)->Unit(benchmark::kMillisecond);

BENCHMARK_MAIN();
