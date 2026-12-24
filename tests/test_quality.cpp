#include "core/Exceptions.h"
#include "core/Order.h"
#include "core/QualityControl.h"

#include <gtest/gtest.h>
#include <limits>

namespace pe
{
    TEST(QualityTest, WholeAndPartiallyAcceptedBatches)
    {
        const auto good = QualityControl::inspect(10, 0);
        EXPECT_EQ(good.accepted, 10);
        EXPECT_EQ(good.scrapped, 0);
        EXPECT_FALSE(good.rejected());
        const auto partial = QualityControl::inspect(100, 1);
        EXPECT_EQ(partial.accepted, 99);
        EXPECT_EQ(partial.defective, 1);
        EXPECT_EQ(partial.scrapped, 1);
    }

    TEST(QualityTest, TwoPercentInclusiveWithoutRounding)
    {
        EXPECT_EQ(QualityControl::inspect(50, 1).accepted, 49);
        EXPECT_TRUE(QualityControl::inspect(49, 1).rejected());
        const auto failed = QualityControl::inspect(50, 2);
        EXPECT_EQ(failed.defective, 2);
        EXPECT_EQ(failed.accepted, 0);
        EXPECT_EQ(failed.scrapped, 50);
        EXPECT_TRUE(QualityControl::inspect(10, 10).rejected());
        constexpr auto max = std::numeric_limits<Quantity>::max();
        EXPECT_EQ(QualityControl::inspect(max, max / 50).accepted, max - max / 50);
        EXPECT_TRUE(QualityControl::inspect(max, max / 50 + 1).rejected());
    }

    TEST(QualityTest, InvalidInputDoesNotChangeOrder)
    {
        EXPECT_THROW(QualityControl::inspect(0, 0), InvalidArgumentError);
        EXPECT_THROW(QualityControl::inspect(-1, 0), InvalidArgumentError);
        Order fresh(1, 2, 50, Priority::Normal);
        EXPECT_THROW(fresh.checkQuality(0), InvalidOrderStateError);
        auto order = Order::fromSnapshot({1, 2, 50, Priority::Normal,
                                          OrderStatus::QualityCheck, 0, ProductionSlot{0, 50}});
        EXPECT_THROW(order.checkQuality(-1), InvalidArgumentError);
        EXPECT_THROW(order.checkQuality(51), InvalidArgumentError);
        EXPECT_FALSE(order.quality());
        EXPECT_EQ(order.status(), OrderStatus::QualityCheck);
    }

    TEST(QualityTest, InspectionIsFinalAndRejectionRetainsHistory)
    {
        auto order = Order::fromSnapshot({1, 2, 50, Priority::Normal,
                                          OrderStatus::QualityCheck, 0, ProductionSlot{0, 50}});
        auto rejected = order;
        EXPECT_EQ(order.checkQuality(1).accepted, 49);
        EXPECT_EQ(order.quantity(), 50);
        EXPECT_EQ(order.status(), OrderStatus::InStock);
        EXPECT_THROW(order.checkQuality(0), InvalidOrderStateError);
        EXPECT_THROW(order.acceptIntoStock(), InvalidOrderStateError);
        order.ship();
        EXPECT_EQ(order.quality()->accepted, 49);
        EXPECT_TRUE(rejected.checkQuality(2).rejected());
        EXPECT_EQ(rejected.status(), OrderStatus::Cancelled);
        EXPECT_TRUE(rejected.slot());
        EXPECT_THROW(rejected.ship(), InvalidOrderStateError);
        EXPECT_THROW(rejected.checkQuality(0), InvalidOrderStateError);
        Order cancelled(3, 2, 50, Priority::Normal);
        cancelled.cancel();
        EXPECT_FALSE(cancelled.quality());
    }
}
