#include <gtest/gtest.h>
#include "core/Order.h"
#include "core/Planner.h"
#include "core/Exceptions.h"

namespace pe
{
    TEST(OrderTest, RejectsInvalidInputAsEnterpriseError)
    {
        EXPECT_THROW(Order(1, 2, 0, Priority::Low), InvalidArgumentError);
        EXPECT_THROW(Order(1, 2, -1, Priority::Low), EnterpriseError);
        EXPECT_THROW(Order(1, 2, 1, static_cast<Priority>(99)), InvalidArgumentError);
    }

    TEST(OrderTest, FollowsProductionCycle)
    {
        std::vector<Order> orders{{1, 7, 3, Priority::High}};
        auto& order = orders.front();
        EXPECT_EQ(order.status(), OrderStatus::New);
        EXPECT_THROW(order.startProduction(0), InvalidOrderStateError);

        Planner{}.buildPlan(10, orders, {{7, {2, {}}}}, {});
        EXPECT_EQ(order.status(), OrderStatus::Planned);
        EXPECT_THROW(order.startProduction(9), InvalidOrderStateError);
        EXPECT_THROW(order.startProduction(11), InvalidOrderStateError);
        order.startProduction(10);
        EXPECT_EQ(order.status(), OrderStatus::InProduction);
        EXPECT_THROW(order.cancel(), InvalidOrderStateError);
        EXPECT_THROW(order.changePriority(Priority::Low), InvalidOrderStateError);
        EXPECT_THROW(order.postpone(25), InvalidOrderStateError);
        EXPECT_THROW(order.acceptIntoStock(), InvalidOrderStateError);
        EXPECT_THROW(order.finishProduction(15), InvalidOrderStateError);

        order.finishProduction(16);
        EXPECT_EQ(order.status(), OrderStatus::QualityCheck);
        EXPECT_THROW(order.ship(), InvalidOrderStateError);
        order.acceptIntoStock();
        EXPECT_EQ(order.status(), OrderStatus::InStock);
        order.ship();
        EXPECT_EQ(order.status(), OrderStatus::Shipped);
        EXPECT_THROW(order.ship(), InvalidOrderStateError);
        EXPECT_THROW(order.cancel(), InvalidOrderStateError);
    }

    TEST(OrderTest, RejectsEarlierStartWithoutLosingSlot)
    {
        std::vector<Order> orders{{1, 7, 1, Priority::High}};
        auto& order = orders.front();
        EXPECT_THROW(order.postpone(-1), InvalidArgumentError);
        Planner{}.buildPlan(10, orders, {{7, {2, {}}}}, {});
        EXPECT_THROW(order.postpone(9), InvalidArgumentError);
        order.changePriority(Priority::High);
        ASSERT_TRUE(order.slot());
        EXPECT_EQ(order.slot()->start, 10);
    }

    TEST(OrderTest, CancellationIsFinal)
    {
        Order order(1, 7, 1, Priority::Normal);
        order.cancel();
        EXPECT_EQ(order.status(), OrderStatus::Cancelled);
        EXPECT_THROW(order.cancel(), InvalidOrderStateError);
        EXPECT_THROW(order.startProduction(0), InvalidOrderStateError);
        EXPECT_THROW(order.changePriority(Priority::Urgent), InvalidOrderStateError);
    }

    TEST(OrderTest, DeadlineIsIndependentOfPostponedStart)
    {
        Order order(1, 2, 1, Priority::High, 60);
        order.postpone(40);
        EXPECT_EQ(order.deadline(), 60);
        EXPECT_EQ(order.earliestStart(), 40);
        EXPECT_THROW(Order(1, 2, 1, Priority::Normal, -1), InvalidArgumentError);
        EXPECT_FALSE(Order(1, 2, 1, Priority::Normal).deadline());
    }
}
