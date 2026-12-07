#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace me {

using OrderId  = std::uint64_t;
using Price    = std::int64_t;   // integer ticks (1 tick = $0.01) - never use floating point for prices
using Quantity = std::uint64_t;
using Sequence = std::uint64_t;  // engine-assigned arrival number; defines time priority

enum class Side : std::uint8_t { Buy, Sell };

constexpr Side opposite(Side s) noexcept { return s == Side::Buy ? Side::Sell : Side::Buy; }
constexpr std::string_view toString(Side s) noexcept { return s == Side::Buy ? "BUY" : "SELL"; }

enum class RejectReason : std::uint8_t {
    None,
    InvalidId,
    InvalidPrice,
    InvalidQuantity,
    DuplicateId,
    UnknownOrder,
};

constexpr std::string_view toString(RejectReason r) noexcept {
    switch (r) {
        case RejectReason::None:            return "None";
        case RejectReason::InvalidId:       return "InvalidId";
        case RejectReason::InvalidPrice:    return "InvalidPrice";
        case RejectReason::InvalidQuantity: return "InvalidQuantity";
        case RejectReason::DuplicateId:     return "DuplicateId";
        case RejectReason::UnknownOrder:    return "UnknownOrder";
    }
    return "?";
}

struct Order {
    OrderId  id        = 0;
    Side     side      = Side::Buy;
    Price    price     = 0;
    Quantity quantity  = 0;  // original quantity
    Quantity remaining = 0;  // unfilled quantity
    Sequence sequence  = 0;  // assigned by the engine on arrival

    Order() = default;
    Order(OrderId id_, Side side_, Price price_, Quantity qty_)
        : id(id_), side(side_), price(price_), quantity(qty_), remaining(qty_) {}

    bool isFilled() const noexcept { return remaining == 0; }
};

// Validation of the static fields of an order (id, price, quantity).
// Duplicate-ID detection needs the book, so it lives in the engine.
inline RejectReason validate(const Order& order) noexcept {
    if (order.id == 0) return RejectReason::InvalidId;
    if (order.price <= 0) return RejectReason::InvalidPrice;
    if (order.quantity == 0 || order.remaining == 0) return RejectReason::InvalidQuantity;
    return RejectReason::None;
}

// Convert a decimal price like 100.25 to ticks (10025). Rounds to nearest tick.
inline Price priceFromDouble(double dollars) noexcept {
    return static_cast<Price>(dollars * 100.0 + (dollars >= 0 ? 0.5 : -0.5));
}

inline std::string priceToString(Price ticks) {
    const Price abs = ticks < 0 ? -ticks : ticks;
    std::string frac = std::to_string(abs % 100);
    if (frac.size() < 2) frac.insert(0, 1, '0');
    return std::string(ticks < 0 ? "-" : "") + "$" + std::to_string(abs / 100) + "." + frac;
}

}  // namespace me
