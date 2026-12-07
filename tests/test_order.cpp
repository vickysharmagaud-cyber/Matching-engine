#include <gtest/gtest.h>

#include "Order.h"
#include "Trade.h"

using namespace me;

TEST(Order, ConstructorSetsRemainingToQuantity) {
    Order o(1, Side::Buy, 10000, 25);
    EXPECT_EQ(o.quantity, 25u);
    EXPECT_EQ(o.remaining, 25u);
    EXPECT_FALSE(o.isFilled());
}

TEST(Order, ValidationAcceptsGoodOrder) {
    EXPECT_EQ(validate(Order(1, Side::Sell, 100, 1)), RejectReason::None);
}

TEST(Order, ValidationRejectsZeroId) {
    EXPECT_EQ(validate(Order(0, Side::Buy, 100, 1)), RejectReason::InvalidId);
}

TEST(Order, ValidationRejectsNonPositivePrice) {
    EXPECT_EQ(validate(Order(1, Side::Buy, 0, 1)), RejectReason::InvalidPrice);
    EXPECT_EQ(validate(Order(1, Side::Buy, -5, 1)), RejectReason::InvalidPrice);
}

TEST(Order, ValidationRejectsZeroQuantity) {
    EXPECT_EQ(validate(Order(1, Side::Buy, 100, 0)), RejectReason::InvalidQuantity);
}

TEST(Order, OppositeSide) {
    EXPECT_EQ(opposite(Side::Buy), Side::Sell);
    EXPECT_EQ(opposite(Side::Sell), Side::Buy);
}

TEST(Price, DecimalConversionRoundsToNearestTick) {
    EXPECT_EQ(priceFromDouble(100.0), 10000);
    EXPECT_EQ(priceFromDouble(100.25), 10025);
    EXPECT_EQ(priceFromDouble(0.01), 1);
    EXPECT_EQ(priceFromDouble(19.99), 1999);  // 19.99*100 is 1998.9999... in binary floating point
}

TEST(Price, FormatsAsDollars) {
    EXPECT_EQ(priceToString(10025), "$100.25");
    EXPECT_EQ(priceToString(5), "$0.05");
    EXPECT_EQ(priceToString(10000), "$100.00");
}

TEST(Trade, ToStringContainsKeyFields) {
    Trade t{7, 1, 2, 10000, 6};
    const std::string s = toString(t);
    EXPECT_NE(s.find("#7"), std::string::npos);
    EXPECT_NE(s.find("qty=6"), std::string::npos);
    EXPECT_NE(s.find("$100.00"), std::string::npos);
}
