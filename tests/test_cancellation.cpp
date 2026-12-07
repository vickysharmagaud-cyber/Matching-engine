#include <gtest/gtest.h>

#include <atomic>
#include <thread>
#include <vector>

#include "MatchingEngine.h"

using namespace me;

namespace {
Order buy(OrderId id, Price p, Quantity q)  { return Order(id, Side::Buy, p, q); }
Order sell(OrderId id, Price p, Quantity q) { return Order(id, Side::Sell, p, q); }
}  // namespace

TEST(Cancel, RemovesRestingOrder) {
    MatchingEngine e;
    e.submit(buy(1, 100, 5));
    EXPECT_TRUE(e.cancel(1));
    EXPECT_TRUE(e.book().empty());
    EXPECT_FALSE(e.book().bestBid().has_value());
    EXPECT_EQ(e.stats().cancels, 1u);
}

TEST(Cancel, UnknownIdReturnsFalse) {
    MatchingEngine e;
    EXPECT_FALSE(e.cancel(42));
    EXPECT_EQ(e.stats().cancels, 0u);
}

TEST(Cancel, DoubleCancelFails) {
    MatchingEngine e;
    e.submit(buy(1, 100, 5));
    EXPECT_TRUE(e.cancel(1));
    EXPECT_FALSE(e.cancel(1));
}

TEST(Cancel, CannotCancelFilledOrder) {
    MatchingEngine e;
    e.submit(buy(1, 100, 5));
    e.submit(sell(2, 100, 5));
    EXPECT_FALSE(e.cancel(1));
}

TEST(Cancel, MiddleOfQueuePreservesOthersOrder) {
    MatchingEngine e;
    e.submit(sell(1, 100, 5));
    e.submit(sell(2, 100, 5));
    e.submit(sell(3, 100, 5));
    e.cancel(2);
    e.submit(buy(4, 100, 10));
    ASSERT_EQ(e.trades().size(), 2u);
    EXPECT_EQ(e.trades()[0].sellOrderId, 1u);
    EXPECT_EQ(e.trades()[1].sellOrderId, 3u);
}

TEST(Cancel, LastOrderAtLevelRemovesLevel) {
    MatchingEngine e;
    e.submit(sell(1, 100, 5));
    e.submit(sell(2, 101, 5));
    e.cancel(1);
    EXPECT_EQ(e.book().levelCount(Side::Sell), 1u);
    EXPECT_EQ(e.book().bestAsk(), 101);
}

TEST(Cancel, PartiallyFilledOrderCanBeCancelled) {
    MatchingEngine e;
    e.submit(sell(1, 100, 10));
    e.submit(buy(2, 100, 4));
    EXPECT_TRUE(e.cancel(1));
    EXPECT_TRUE(e.book().empty());
}

TEST(Modify, UnknownOrderRejected) {
    MatchingEngine e;
    EXPECT_EQ(e.modify(9, 100, 5).reason, RejectReason::UnknownOrder);
}

TEST(Modify, InvalidArgumentsRejectedAndOrderUntouched) {
    MatchingEngine e;
    e.submit(buy(1, 100, 5));
    EXPECT_EQ(e.modify(1, 0, 5).reason, RejectReason::InvalidPrice);
    EXPECT_EQ(e.modify(1, 100, 0).reason, RejectReason::InvalidQuantity);
    ASSERT_NE(e.book().find(1), nullptr);
    EXPECT_EQ(e.book().find(1)->remaining, 5u);
}

TEST(Modify, QuantityReductionKeepsTimePriority) {
    MatchingEngine e;
    e.submit(sell(1, 100, 10));
    e.submit(sell(2, 100, 10));
    EXPECT_TRUE(e.modify(1, 100, 4).accepted);  // shrink order 1
    e.submit(buy(3, 100, 5));
    ASSERT_EQ(e.trades().size(), 2u);
    EXPECT_EQ(e.trades()[0].sellOrderId, 1u);   // still first in queue
    EXPECT_EQ(e.trades()[0].quantity, 4u);
    EXPECT_EQ(e.trades()[1].sellOrderId, 2u);
}

TEST(Modify, QuantityIncreaseLosesTimePriority) {
    MatchingEngine e;
    e.submit(sell(1, 100, 5));
    e.submit(sell(2, 100, 5));
    e.modify(1, 100, 8);        // increase => goes to back of queue
    e.submit(buy(3, 100, 5));
    ASSERT_EQ(e.trades().size(), 1u);
    EXPECT_EQ(e.trades()[0].sellOrderId, 2u);
}

TEST(Modify, PriceChangeMovesOrderToNewLevel) {
    MatchingEngine e;
    e.submit(buy(1, 99, 5));
    e.modify(1, 100, 5);
    EXPECT_EQ(e.book().bestBid(), 100);
    EXPECT_EQ(e.book().levelCount(Side::Buy), 1u);
}

TEST(Modify, PriceChangeCanCrossAndTradeImmediately) {
    MatchingEngine e;
    e.submit(sell(1, 101, 5));
    e.submit(buy(2, 100, 5));
    auto r = e.modify(2, 101, 5);
    EXPECT_TRUE(r.accepted);
    EXPECT_EQ(r.filled, 5u);
    ASSERT_EQ(e.trades().size(), 1u);
    EXPECT_EQ(e.trades()[0].price, 101);
    EXPECT_TRUE(e.book().empty());
}

TEST(Modify, StatsCountModifies) {
    MatchingEngine e;
    e.submit(buy(1, 100, 5));
    e.modify(1, 100, 3);
    e.modify(1, 99, 3);
    EXPECT_EQ(e.stats().modifies, 2u);
}

// ---- Concurrent ingestion -----------------------------------------------------------------

TEST(Async, ProcessesAllOrdersFromManyProducers) {
    constexpr int kThreads = 4;
    constexpr int kPerThread = 5000;
    AsyncMatchingEngine async;
    std::vector<std::thread> producers;
    for (int t = 0; t < kThreads; ++t) {
        producers.emplace_back([&, t] {
            for (int i = 0; i < kPerThread; ++i) {
                const OrderId id = static_cast<OrderId>(t) * kPerThread + i + 1;
                // Buy/sell at the same price => everything can eventually match.
                async.submit(Order(id, (t % 2) ? Side::Buy : Side::Sell, 10000, 1));
            }
        });
    }
    for (auto& p : producers) p.join();
    async.stop();

    const auto& s = async.engine().stats();
    EXPECT_EQ(s.ordersReceived, static_cast<std::uint64_t>(kThreads) * kPerThread);
    EXPECT_EQ(s.ordersRejected, 0u);
    // 2 buy threads and 2 sell threads with equal quantity: book must fully clear.
    EXPECT_TRUE(async.engine().book().empty());
    EXPECT_EQ(s.volume, static_cast<std::uint64_t>(kThreads / 2) * kPerThread);
}

TEST(Async, PreservesPerProducerOrdering) {
    AsyncMatchingEngine async;
    async.submit(Order(1, Side::Sell, 100, 5));
    async.cancel(1);
    async.submit(Order(2, Side::Buy, 100, 5));  // must NOT trade: order 1 was cancelled first
    async.stop();
    EXPECT_TRUE(async.engine().trades().empty());
    EXPECT_EQ(async.engine().book().orderCount(), 1u);
}

TEST(Async, StopIsIdempotentAndDrainsQueue) {
    AsyncMatchingEngine async;
    for (OrderId i = 1; i <= 1000; ++i) async.submit(Order(i, Side::Buy, 100, 1));
    async.stop();
    async.stop();
    EXPECT_EQ(async.engine().book().orderCount(), 1000u);
}
