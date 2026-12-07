#pragma once

#include <functional>
#include <list>
#include <map>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "Order.h"

namespace me {

struct PriceLevel {
    Price    price = 0;
    Quantity totalQuantity = 0;
    std::size_t orderCount = 0;
};

// Two-sided limit order book.
//   * std::map<Price, std::list<Order>>    -> sorted price levels, FIFO queue per level
//   * std::unordered_map<OrderId, Locator> -> O(1) lookup, O(1) cancel via stored list iterator
// The book never matches by itself; MatchingEngine drives it.
class OrderBook {
public:
    // Insert a resting order at the back of its price level (time priority = insertion order).
    void add(const Order& order);

    // Remove an order. Returns the removed order or nullopt if unknown.
    std::optional<Order> cancel(OrderId id);

    // Reduce remaining quantity in place (keeps time priority). Returns false if the order is
    // unknown or newRemaining is 0 or >= current remaining.
    bool reduce(OrderId id, Quantity newRemaining);

    bool contains(OrderId id) const { return index_.contains(id); }
    const Order* find(OrderId id) const;

    // Best (highest) bid / best (lowest) ask.
    std::optional<Price> bestBid() const;
    std::optional<Price> bestAsk() const;

    // Oldest order at the best price level on `side`; nullptr if that side is empty.
    Order* front(Side side);

    // Fill `qty` of the front order on `side`; removes it if fully filled.
    void fillFront(Side side, Quantity qty);

    std::size_t orderCount() const { return index_.size(); }
    std::size_t levelCount(Side side) const { return side == Side::Buy ? bids_.size() : asks_.size(); }
    bool empty() const { return index_.empty(); }

    // Aggregated depth, best price first. maxLevels == 0 means all levels.
    std::vector<PriceLevel> depth(Side side, std::size_t maxLevels = 0) const;

    // Orders in the exact priority order they would be matched on `side`.
    std::vector<Order> ordersInPriority(Side side) const;

    std::string toString(std::size_t maxLevels = 10) const;

private:
    using Queue = std::list<Order>;

    struct Locator {
        Side side;
        Price price;
        Queue::iterator it;
    };

    std::map<Price, Queue, std::greater<Price>> bids_;  // best bid first
    std::map<Price, Queue, std::less<Price>>    asks_;  // best ask first
    std::unordered_map<OrderId, Locator> index_;
};

}  // namespace me
