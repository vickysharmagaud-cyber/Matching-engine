#include "OrderBook.h"

#include <iomanip>
#include <sstream>

namespace me {

void OrderBook::add(const Order& order) {
    auto insertInto = [&](auto& side) {
        auto& queue = side[order.price];
        queue.push_back(order);
        index_[order.id] = Locator{order.side, order.price, std::prev(queue.end())};
    };
    if (order.side == Side::Buy) insertInto(bids_);
    else                         insertInto(asks_);
}

std::optional<Order> OrderBook::cancel(OrderId id) {
    auto found = index_.find(id);
    if (found == index_.end()) return std::nullopt;

    const Locator loc = found->second;
    Order removed = *loc.it;

    auto eraseFrom = [&](auto& side) {
        auto levelIt = side.find(loc.price);
        levelIt->second.erase(loc.it);
        if (levelIt->second.empty()) side.erase(levelIt);  // never keep empty price levels
    };
    if (loc.side == Side::Buy) eraseFrom(bids_);
    else                       eraseFrom(asks_);

    index_.erase(found);
    return removed;
}

bool OrderBook::reduce(OrderId id, Quantity newRemaining) {
    auto found = index_.find(id);
    if (found == index_.end()) return false;
    Order& o = *found->second.it;
    if (newRemaining == 0 || newRemaining >= o.remaining) return false;
    o.remaining = newRemaining;
    return true;
}

const Order* OrderBook::find(OrderId id) const {
    auto found = index_.find(id);
    return found == index_.end() ? nullptr : &*found->second.it;
}

std::optional<Price> OrderBook::bestBid() const {
    if (bids_.empty()) return std::nullopt;
    return bids_.begin()->first;
}

std::optional<Price> OrderBook::bestAsk() const {
    if (asks_.empty()) return std::nullopt;
    return asks_.begin()->first;
}

Order* OrderBook::front(Side side) {
    if (side == Side::Buy) return bids_.empty() ? nullptr : &bids_.begin()->second.front();
    return asks_.empty() ? nullptr : &asks_.begin()->second.front();
}

void OrderBook::fillFront(Side side, Quantity qty) {
    Order* o = front(side);
    if (!o) return;
    if (qty >= o->remaining) {
        cancel(o->id);  // fully filled: remove from level + index (and drop empty level)
    } else {
        o->remaining -= qty;
    }
}

namespace {
template <typename SideMap>
std::vector<PriceLevel> collectDepth(const SideMap& side, std::size_t maxLevels) {
    std::vector<PriceLevel> out;
    for (const auto& [price, queue] : side) {
        if (maxLevels && out.size() >= maxLevels) break;
        PriceLevel lvl;
        lvl.price = price;
        lvl.orderCount = queue.size();
        for (const Order& o : queue) lvl.totalQuantity += o.remaining;
        out.push_back(lvl);
    }
    return out;
}

template <typename SideMap>
std::vector<Order> collectOrders(const SideMap& side) {
    std::vector<Order> out;
    for (const auto& [price, queue] : side)
        for (const Order& o : queue) out.push_back(o);
    return out;
}
}  // namespace

std::vector<PriceLevel> OrderBook::depth(Side side, std::size_t maxLevels) const {
    return side == Side::Buy ? collectDepth(bids_, maxLevels) : collectDepth(asks_, maxLevels);
}

std::vector<Order> OrderBook::ordersInPriority(Side side) const {
    return side == Side::Buy ? collectOrders(bids_) : collectOrders(asks_);
}

std::string OrderBook::toString(std::size_t maxLevels) const {
    std::ostringstream os;
    os << "----------- ORDER BOOK -----------\n";
    auto asks = depth(Side::Sell, maxLevels);
    for (auto it = asks.rbegin(); it != asks.rend(); ++it)  // highest ask on top
        os << "  ASK  " << std::setw(10) << priceToString(it->price) << "  qty " << std::setw(8)
           << it->totalQuantity << "  (" << it->orderCount << " orders)\n";
    os << "  -------- spread --------\n";
    for (const auto& lvl : depth(Side::Buy, maxLevels))
        os << "  BID  " << std::setw(10) << priceToString(lvl.price) << "  qty " << std::setw(8)
           << lvl.totalQuantity << "  (" << lvl.orderCount << " orders)\n";
    os << "----------------------------------\n";
    return os.str();
}

}  // namespace me
