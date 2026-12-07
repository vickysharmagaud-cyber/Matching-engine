#include <gtest/gtest.h>

#include "MatchingEngine.h"

using namespace me;

namespace {
Order buy(OrderId id, Price p, Quantity q)  { return Order(id, Side::Buy, p, q); }
Order sell(OrderId id, Price p, Quantity q) { return Order(id, Side::Sell, p, q); }
}  // namespace

TEST(Matching, NonCrossingOrdersRest) {
    MatchingEngine e;
    e.submit(buy(1, 100, 10));
    e.submit(sell(2, 101, 10));
    EXPECT_TRUE(e.trades().empty());
    EXPECT_EQ(e.book().bestBid(), 100);
    EXPECT_EQ(e.book().bestAsk(), 101);
}

// The worked example from the project description.
TEST(Matching, WorkedExampleFromSpec) {
    MatchingEngine e;
    e.submit(buy(1, 10000, 10));   // A
    e.submit(buy(2, 9900, 5));     // B
    auto r = e.submit(sell(3, 10000, 6));  // C matches A
    e.submit(sell(4, 10100, 8));   // D

    ASSERT_EQ(e.trades().size(), 1u);
    const Trade& t = e.trades()[0];
    EXPECT_EQ(t.buyOrderId, 1u);
    EXPECT_EQ(t.sellOrderId, 3u);
    EXPECT_EQ(t.quantity, 6u);
    EXPECT_EQ(t.price, 10000);
    EXPECT_EQ(r.filled, 6u);
    EXPECT_EQ(r.resting, 0u);

    ASSERT_NE(e.book().find(1), nullptr);
    EXPECT_EQ(e.book().find(1)->remaining, 4u);  // "Buyer A has 4 shares remaining"
    EXPECT_EQ(e.book().find(3), nullptr);        // C fully filled
}

TEST(Matching, TradeExecutesAtRestingOrderPrice) {
    MatchingEngine e;
    e.submit(sell(1, 100, 5));
    e.submit(buy(2, 105, 5));  // aggressive buyer willing to pay 105
    ASSERT_EQ(e.trades().size(), 1u);
    EXPECT_EQ(e.trades()[0].price, 100);  // price improvement goes to the aggressor
}

TEST(Matching, PriceTimePriority_SamePriceFIFO) {
    MatchingEngine e;
    e.submit(sell(1, 100, 5));  // first
    e.submit(sell(2, 100, 5));  // second
    e.submit(buy(3, 100, 7));
    ASSERT_EQ(e.trades().size(), 2u);
    EXPECT_EQ(e.trades()[0].sellOrderId, 1u);
    EXPECT_EQ(e.trades()[0].quantity, 5u);
    EXPECT_EQ(e.trades()[1].sellOrderId, 2u);
    EXPECT_EQ(e.trades()[1].quantity, 2u);
    EXPECT_EQ(e.book().find(2)->remaining, 3u);
}

TEST(Matching, PriceTimePriority_BetterPriceFirst) {
    MatchingEngine e;
    e.submit(sell(1, 102, 5));
    e.submit(sell(2, 100, 5));  // arrived later but better price
    e.submit(sell(3, 101, 5));
    e.submit(buy(4, 102, 10));
    ASSERT_EQ(e.trades().size(), 2u);
    EXPECT_EQ(e.trades()[0].sellOrderId, 2u);
    EXPECT_EQ(e.trades()[0].price, 100);
    EXPECT_EQ(e.trades()[1].sellOrderId, 3u);
    EXPECT_EQ(e.trades()[1].price, 101);
    EXPECT_NE(e.book().find(1), nullptr);  // 102 untouched
}

TEST(Matching, IncomingSellMatchesHighestBidFirst) {
    MatchingEngine e;
    e.submit(buy(1, 99, 5));
    e.submit(buy(2, 101, 5));
    e.submit(buy(3, 100, 5));
    e.submit(sell(4, 99, 12));
    ASSERT_EQ(e.trades().size(), 3u);
    EXPECT_EQ(e.trades()[0].buyOrderId, 2u);
    EXPECT_EQ(e.trades()[1].buyOrderId, 3u);
    EXPECT_EQ(e.trades()[2].buyOrderId, 1u);
    EXPECT_EQ(e.trades()[2].quantity, 2u);
}

TEST(Matching, AggressiveOrderSweepsMultipleLevelsAndRestsRemainder) {
    MatchingEngine e;
    e.submit(sell(1, 100, 3));
    e.submit(sell(2, 101, 3));
    auto r = e.submit(buy(3, 101, 10));
    EXPECT_EQ(r.filled, 6u);
    EXPECT_EQ(r.resting, 4u);
    EXPECT_EQ(r.tradeCount, 2u);
    EXPECT_FALSE(e.book().bestAsk().has_value());
    EXPECT_EQ(e.book().bestBid(), 101);
    EXPECT_EQ(e.book().find(3)->remaining, 4u);
}

TEST(Matching, PartialFillLeavesRestingOrderWithPriority) {
    MatchingEngine e;
    e.submit(sell(1, 100, 10));
    e.submit(sell(2, 100, 10));
    e.submit(buy(3, 100, 4));   // partially fills order 1
    e.submit(buy(4, 100, 8));   // must finish order 1 (6) before touching order 2 (2)
    ASSERT_EQ(e.trades().size(), 3u);
    EXPECT_EQ(e.trades()[1].sellOrderId, 1u);
    EXPECT_EQ(e.trades()[1].quantity, 6u);
    EXPECT_EQ(e.trades()[2].sellOrderId, 2u);
    EXPECT_EQ(e.trades()[2].quantity, 2u);
}

TEST(Matching, EmptyLevelsAreRemoved) {
    MatchingEngine e;
    e.submit(sell(1, 100, 5));
    e.submit(buy(2, 100, 5));
    EXPECT_TRUE(e.book().empty());
    EXPECT_EQ(e.book().levelCount(Side::Sell), 0u);
    EXPECT_EQ(e.book().levelCount(Side::Buy), 0u);
}

TEST(Matching, TradeIdsAreSequential) {
    MatchingEngine e;
    e.submit(sell(1, 100, 1));
    e.submit(sell(2, 100, 1));
    e.submit(buy(3, 100, 2));
    ASSERT_EQ(e.trades().size(), 2u);
    EXPECT_EQ(e.trades()[0].tradeId, 1u);
    EXPECT_EQ(e.trades()[1].tradeId, 2u);
}

TEST(Matching, StatsAreTracked) {
    MatchingEngine e;
    e.submit(sell(1, 100, 5));
    e.submit(buy(2, 100, 3));
    e.submit(buy(0, 100, 3));  // rejected
    const auto& s = e.stats();
    EXPECT_EQ(s.ordersReceived, 3u);
    EXPECT_EQ(s.ordersAccepted, 2u);
    EXPECT_EQ(s.ordersRejected, 1u);
    EXPECT_EQ(s.trades, 1u);
    EXPECT_EQ(s.volume, 3u);
}

TEST(Matching, TradeCallbackFires) {
    MatchingEngine e;
    int calls = 0;
    e.setTradeCallback([&](const Trade& t) { ++calls; EXPECT_EQ(t.quantity, 5u); });
    e.submit(sell(1, 100, 5));
    e.submit(buy(2, 100, 5));
    EXPECT_EQ(calls, 1);
}

TEST(Matching, RecordTradesCanBeDisabled) {
    MatchingEngine e(EngineConfig{.recordTrades = false});
    e.submit(sell(1, 100, 5));
    e.submit(buy(2, 100, 5));
    EXPECT_TRUE(e.trades().empty());
    EXPECT_EQ(e.stats().trades, 1u);
}

TEST(Validation, RejectsInvalidOrders) {
    MatchingEngine e;
    EXPECT_EQ(e.submit(buy(0, 100, 1)).reason, RejectReason::InvalidId);
    EXPECT_EQ(e.submit(buy(1, 0, 1)).reason, RejectReason::InvalidPrice);
    EXPECT_EQ(e.submit(buy(1, -3, 1)).reason, RejectReason::InvalidPrice);
    EXPECT_EQ(e.submit(buy(1, 100, 0)).reason, RejectReason::InvalidQuantity);
    EXPECT_TRUE(e.book().empty());
}

TEST(Validation, RejectsDuplicateLiveId) {
    MatchingEngine e;
    EXPECT_TRUE(e.submit(buy(1, 100, 5)).accepted);
    auto r = e.submit(sell(1, 200, 5));
    EXPECT_FALSE(r.accepted);
    EXPECT_EQ(r.reason, RejectReason::DuplicateId);
    EXPECT_EQ(e.book().orderCount(), 1u);
}

TEST(Validation, IdCanBeReusedAfterFullFill) {
    MatchingEngine e;
    e.submit(buy(1, 100, 5));
    e.submit(sell(2, 100, 5));  // fills order 1 completely
    EXPECT_TRUE(e.submit(buy(1, 100, 5)).accepted);
}

TEST(Matching, LargeRandomishSequenceKeepsBookUncrossed) {
    MatchingEngine e;
    std::uint64_t x = 88172645463325252ull;  // xorshift, deterministic
    auto next = [&] { x ^= x << 13; x ^= x >> 7; x ^= x << 17; return x; };
    for (OrderId id = 1; id <= 20000; ++id) {
        Side s = (next() & 1) ? Side::Buy : Side::Sell;
        Price p = 9900 + static_cast<Price>(next() % 200);
        e.submit(Order(id, s, p, 1 + next() % 50));
        auto bb = e.book().bestBid();
        auto ba = e.book().bestAsk();
        if (bb && ba) ASSERT_LT(*bb, *ba) << "book crossed after order " << id;
    }
}
