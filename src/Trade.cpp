#include "Trade.h"

#include <ostream>
#include <sstream>

namespace me {

std::string toString(const Trade& t) {
    std::ostringstream os;
    os << "TRADE #" << t.tradeId << ": buy=" << t.buyOrderId << " sell=" << t.sellOrderId
       << " qty=" << t.quantity << " @ " << priceToString(t.price);
    return os.str();
}

std::ostream& operator<<(std::ostream& os, const Trade& t) { return os << toString(t); }

}  // namespace me
