#pragma once

#include <iosfwd>
#include <string>

#include "Order.h"

namespace me {

struct Trade {
    Sequence tradeId = 0;
    OrderId  buyOrderId = 0;
    OrderId  sellOrderId = 0;
    Price    price = 0;      // always the price of the resting (passive) order
    Quantity quantity = 0;

    bool operator==(const Trade&) const = default;
};

std::string toString(const Trade& t);
std::ostream& operator<<(std::ostream& os, const Trade& t);

}  // namespace me
