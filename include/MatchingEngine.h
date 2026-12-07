#pragma once

#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <queue>
#include <thread>
#include <variant>
#include <vector>

#include "Order.h"
#include "OrderBook.h"
#include "Trade.h"

namespace me {

struct EngineStats {
    std::uint64_t ordersReceived = 0;
    std::uint64_t ordersAccepted = 0;
    std::uint64_t ordersRejected = 0;
    std::uint64_t cancels = 0;
    std::uint64_t modifies = 0;
    std::uint64_t trades = 0;
    std::uint64_t volume = 0;  // total shares traded
};

struct EngineConfig {
    bool recordTrades = true;  // keep full trade history in memory (turn off for huge benchmarks)
};

struct SubmitResult {
    bool accepted = false;
    RejectReason reason = RejectReason::None;
    Quantity filled = 0;     // quantity executed immediately on arrival
    Quantity resting = 0;    // quantity left on the book
    std::size_t tradeCount = 0;
};

// Deterministic, single-threaded matching core. Price-time priority.
// NOT thread-safe by design: use AsyncMatchingEngine for concurrent ingestion.
class MatchingEngine {
public:
    using TradeCallback = std::function<void(const Trade&)>;

    explicit MatchingEngine(EngineConfig cfg = {}) : cfg_(cfg) {}

    SubmitResult submit(Order order);
    bool cancel(OrderId id);

    // Modify semantics:
    //   * same price and smaller quantity -> reduced in place, keeps time priority
    //   * anything else                   -> cancel/replace: loses priority, may match immediately
    SubmitResult modify(OrderId id, Price newPrice, Quantity newQuantity);

    void setTradeCallback(TradeCallback cb) { onTrade_ = std::move(cb); }

    const OrderBook& book() const { return book_; }
    const std::vector<Trade>& trades() const { return trades_; }
    const EngineStats& stats() const { return stats_; }

private:
    SubmitResult match(Order& order);
    void recordTrade(const Order& incoming, const Order& resting, Quantity qty);

    EngineConfig cfg_;
    OrderBook book_;
    std::vector<Trade> trades_;
    EngineStats stats_;
    TradeCallback onTrade_;
    Sequence nextSequence_ = 1;
    Sequence nextTradeId_ = 1;
};

// ---------------------------------------------------------------------------------------------
// Concurrent ingestion: many producer threads enqueue commands, ONE consumer thread applies them
// to the single-threaded engine in queue order. Matching stays deterministic *given the queue
// order*, and no locks are needed inside the engine itself.
// ---------------------------------------------------------------------------------------------
struct NewOrderCmd { Order order; };
struct CancelCmd   { OrderId id; };
struct ModifyCmd   { OrderId id; Price price; Quantity quantity; };
using Command = std::variant<NewOrderCmd, CancelCmd, ModifyCmd>;

class AsyncMatchingEngine {
public:
    explicit AsyncMatchingEngine(EngineConfig cfg = {});
    ~AsyncMatchingEngine();

    AsyncMatchingEngine(const AsyncMatchingEngine&) = delete;
    AsyncMatchingEngine& operator=(const AsyncMatchingEngine&) = delete;

    // Thread-safe; callable from any number of producers.
    void submit(const Order& order) { push(NewOrderCmd{order}); }
    void cancel(OrderId id) { push(CancelCmd{id}); }
    void modify(OrderId id, Price price, Quantity qty) { push(ModifyCmd{id, price, qty}); }

    // Process everything still queued, then stop the worker. Idempotent.
    void stop();

    // Only access after stop(): the engine is owned by the worker thread until then.
    const MatchingEngine& engine() const { return engine_; }

private:
    void push(Command cmd);
    void run();

    MatchingEngine engine_;
    std::queue<Command> queue_;
    std::mutex mutex_;
    std::condition_variable cv_;
    bool stopping_ = false;
    std::thread worker_;
};

}  // namespace me
