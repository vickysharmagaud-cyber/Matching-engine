// Per-operation latency report: average, median, p95, p99, p99.9, max + overall throughput.
//   ./build/benchmarks/latency_report [numOps=1000000] [seed=42]
//
// Methodology notes (also in docs/architecture.md):
//  * Latency pass: each op is timed individually with steady_clock. The clock reads themselves cost
//    roughly 20-40 ns, which is included in every sample - treat very small numbers accordingly.
//  * Throughput pass: a separate run with NO per-op timing, so it is not skewed by clock overhead.
//  * Workload is generated up-front from a fixed seed, so runs are reproducible.
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <vector>

#include "MatchingEngine.h"
#include "workload.h"

using Clock = std::chrono::steady_clock;

static double percentile(const std::vector<std::uint64_t>& sorted, double p) {
    if (sorted.empty()) return 0;
    const std::size_t idx = std::min(sorted.size() - 1, static_cast<std::size_t>(p / 100.0 * sorted.size()));
    return static_cast<double>(sorted[idx]);
}

int main(int argc, char** argv) {
    bench::WorkloadConfig cfg;
    if (argc > 1) cfg.numOps = std::strtoull(argv[1], nullptr, 10);
    if (argc > 2) cfg.seed = std::strtoull(argv[2], nullptr, 10);

    std::cout << "Generating " << cfg.numOps << " ops (seed " << cfg.seed << ")...\n";
    const auto ops = bench::generateWorkload(cfg);

    // ---- Pass 1: latency ------------------------------------------------------------------
    std::vector<std::uint64_t> ns;
    ns.reserve(ops.size());
    {
        me::MatchingEngine e(me::EngineConfig{.recordTrades = false});
        for (const auto& op : ops) {
            const auto t0 = Clock::now();
            bench::apply(e, op);
            const auto t1 = Clock::now();
            ns.push_back(static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count()));
        }
    }
    std::vector<std::uint64_t> sorted = ns;
    std::sort(sorted.begin(), sorted.end());
    const double avg = static_cast<double>(std::accumulate(ns.begin(), ns.end(), std::uint64_t{0})) / ns.size();

    // ---- Pass 2: throughput (no per-op timing) ---------------------------------------------
    me::EngineStats stats;
    double seconds = 0;
    {
        me::MatchingEngine e(me::EngineConfig{.recordTrades = false});
        const auto t0 = Clock::now();
        for (const auto& op : ops) bench::apply(e, op);
        const auto t1 = Clock::now();
        seconds = std::chrono::duration<double>(t1 - t0).count();
        stats = e.stats();
    }

    std::cout << std::fixed << std::setprecision(1);
    std::cout << "\nLatency per operation (ns, includes ~clock overhead):\n"
              << "  average : " << avg << "\n"
              << "  median  : " << percentile(sorted, 50) << "\n"
              << "  p95     : " << percentile(sorted, 95) << "\n"
              << "  p99     : " << percentile(sorted, 99) << "\n"
              << "  p99.9   : " << percentile(sorted, 99.9) << "\n"
              << "  max     : " << static_cast<double>(sorted.back()) << "\n";
    std::cout << std::setprecision(0) << "\nThroughput: " << ops.size() / seconds << " ops/sec ("
              << std::setprecision(3) << seconds << " s for " << ops.size() << " ops)\n";
    std::cout << "Engine stats: received=" << stats.ordersReceived << " accepted=" << stats.ordersAccepted
              << " rejected=" << stats.ordersRejected << " cancels=" << stats.cancels
              << " modifies=" << stats.modifies << " trades=" << stats.trades
              << " volume=" << stats.volume << "\n";
    return 0;
}
