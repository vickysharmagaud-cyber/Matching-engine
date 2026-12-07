#pragma once
// Deterministic synthetic workload shared by the benchmarks. Fixed seed => identical input every
// run, so results are comparable across machines, compilers and code changes.
#include <cstdint>
#include <random>
#include <vector>

#include "Order.h"

namespace bench {

enum class OpKind : std::uint8_t { New, Cancel, Modify };

struct Op {
    OpKind kind;
    me::OrderId id;
    me::Side side;
    me::Price price;
    me::Quantity qty;
};

struct WorkloadConfig {
    std::size_t numOps = 1'000'000;
    std::uint64_t seed = 42;
    me::Price midPrice = 10000;      // $100.00
    double priceStdDevTicks = 25.0;  // order prices ~ Normal(mid, sd): most flow near the touch
    double cancelFraction = 0.20;
    double modifyFraction = 0.10;
};

inline std::vector<Op> generateWorkload(const WorkloadConfig& cfg = {}) {
    std::mt19937_64 rng(cfg.seed);
    std::normal_distribution<double> priceDist(static_cast<double>(cfg.midPrice), cfg.priceStdDevTicks);
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    std::uniform_int_distribution<me::Quantity> qtyDist(1, 100);

    std::vector<Op> ops;
    ops.reserve(cfg.numOps);
    me::OrderId nextId = 1;

    auto randomPrice = [&] {
        auto p = static_cast<me::Price>(priceDist(rng));
        return p < 1 ? me::Price{1} : p;
    };

    for (std::size_t i = 0; i < cfg.numOps; ++i) {
        const double r = unit(rng);
        if (nextId > 1 && r < cfg.cancelFraction) {
            // Cancel a random earlier id (it may already be filled -> engine rejects; realistic).
            std::uniform_int_distribution<me::OrderId> pick(1, nextId - 1);
            ops.push_back({OpKind::Cancel, pick(rng), me::Side::Buy, 0, 0});
        } else if (nextId > 1 && r < cfg.cancelFraction + cfg.modifyFraction) {
            std::uniform_int_distribution<me::OrderId> pick(1, nextId - 1);
            ops.push_back({OpKind::Modify, pick(rng), me::Side::Buy, randomPrice(), qtyDist(rng)});
        } else {
            const me::Side side = unit(rng) < 0.5 ? me::Side::Buy : me::Side::Sell;
            ops.push_back({OpKind::New, nextId++, side, randomPrice(), qtyDist(rng)});
        }
    }
    return ops;
}

template <typename Engine>
inline void apply(Engine& e, const Op& op) {
    switch (op.kind) {
        case OpKind::New:    e.submit(me::Order(op.id, op.side, op.price, op.qty)); break;
        case OpKind::Cancel: e.cancel(op.id); break;
        case OpKind::Modify: e.modify(op.id, op.price, op.qty); break;
    }
}

}  // namespace bench
