#include "MatchingEngine.h"

#include <algorithm>
#include <type_traits>

namespace me {

SubmitResult MatchingEngine::submit(Order order) {
    ++stats_.ordersReceived;

    SubmitResult result;
    if (RejectReason r = validate(order); r != RejectReason::None) {
        ++stats_.ordersRejected;
        result.reason = r;
        return result;
    }
    if (book_.contains(order.id)) {
        ++stats_.ordersRejected;
        result.reason = RejectReason::DuplicateId;
        return result;
    }

    order.remaining = order.quantity;
    order.sequence = nextSequence_++;
    ++stats_.ordersAccepted;

    result = match(order);
    result.accepted = true;
    return result;
}

SubmitResult MatchingEngine::match(Order& incoming) {
    SubmitResult result;
    const Side restingSide = opposite(incoming.side);

    while (incoming.remaining > 0) {
        Order* best = book_.front(restingSide);  // best price, oldest first => price-time priority
        if (!best) break;

        const bool crosses = incoming.side == Side::Buy ? incoming.price >= best->price
                                                        : incoming.price <= best->price;
        if (!crosses) break;

        const Quantity qty = std::min(incoming.remaining, best->remaining);
        recordTrade(incoming, *best, qty);  // must run before fillFront (best may be erased)

        incoming.remaining -= qty;
        result.filled += qty;
        ++result.tradeCount;
        book_.fillFront(restingSide, qty);
    }

    if (incoming.remaining > 0) {
        book_.add(incoming);
        result.resting = incoming.remaining;
    }
    return result;
}

void MatchingEngine::recordTrade(const Order& incoming, const Order& resting, Quantity qty) {
    Trade t;
    t.tradeId = nextTradeId_++;
    t.buyOrderId  = incoming.side == Side::Buy ? incoming.id : resting.id;
    t.sellOrderId = incoming.side == Side::Buy ? resting.id : incoming.id;
    t.price = resting.price;  // trades execute at the passive order's price
    t.quantity = qty;

    ++stats_.trades;
    stats_.volume += qty;
    if (cfg_.recordTrades) trades_.push_back(t);
    if (onTrade_) onTrade_(t);
}

bool MatchingEngine::cancel(OrderId id) {
    if (!book_.cancel(id)) return false;
    ++stats_.cancels;
    return true;
}

SubmitResult MatchingEngine::modify(OrderId id, Price newPrice, Quantity newQuantity) {
    SubmitResult result;
    const Order* existing = book_.find(id);
    if (!existing) {
        result.reason = RejectReason::UnknownOrder;
        return result;
    }
    if (newPrice <= 0) { result.reason = RejectReason::InvalidPrice; return result; }
    if (newQuantity == 0) { result.reason = RejectReason::InvalidQuantity; return result; }

    ++stats_.modifies;

    // Size reduction at the same price keeps queue position (standard exchange behaviour).
    if (newPrice == existing->price && newQuantity < existing->remaining) {
        book_.reduce(id, newQuantity);
        result.accepted = true;
        result.resting = newQuantity;
        return result;
    }

    // Otherwise: cancel/replace. Loses time priority and may cross the spread immediately.
    Order replacement(id, existing->side, newPrice, newQuantity);
    book_.cancel(id);
    replacement.sequence = nextSequence_++;
    result = match(replacement);
    result.accepted = true;
    return result;
}

// ------------------------------------------------------------------------------------------
// AsyncMatchingEngine
// ------------------------------------------------------------------------------------------

AsyncMatchingEngine::AsyncMatchingEngine(EngineConfig cfg)
    : engine_(cfg), worker_([this] { run(); }) {}

AsyncMatchingEngine::~AsyncMatchingEngine() { stop(); }

void AsyncMatchingEngine::push(Command cmd) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        queue_.push(std::move(cmd));
    }
    cv_.notify_one();
}

void AsyncMatchingEngine::stop() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_ = true;
    }
    cv_.notify_all();
    if (worker_.joinable()) worker_.join();
}

void AsyncMatchingEngine::run() {
    std::queue<Command> batch;
    for (;;) {
        {
            std::unique_lock<std::mutex> lock(mutex_);
            cv_.wait(lock, [this] { return stopping_ || !queue_.empty(); });
            if (queue_.empty() && stopping_) return;
            std::swap(batch, queue_);  // grab everything at once: one lock per batch, not per order
        }
        while (!batch.empty()) {
            std::visit(
                [this](auto&& cmd) {
                    using T = std::decay_t<decltype(cmd)>;
                    if constexpr (std::is_same_v<T, NewOrderCmd>)    engine_.submit(cmd.order);
                    else if constexpr (std::is_same_v<T, CancelCmd>) engine_.cancel(cmd.id);
                    else                                             engine_.modify(cmd.id, cmd.price, cmd.quantity);
                },
                batch.front());
            batch.pop();
        }
    }
}

}  // namespace me
