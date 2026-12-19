#include <gtest/gtest.h>
#include "Planner.h"
#include "core/Exceptions.h"
#include <limits>

namespace pe
{
    class PlannerTest : public testing::Test
    {
    protected:
        Planner planner;
        std::vector<Order> orders{{8, 1, 2, Priority::Normal}, {3, 2, 1, Priority::Normal}};
        std::map<ProductId, ProductionRecipe> recipes{
            {1, {5, {{10, 2}, {20, 1}}}},
            {2, {3, {{10, 3}}}}
        };
        MaterialAmounts stock{{10, 7}, {20, 2}};

        ProductionPlan plan(SimTime now = 0)
        {
            return planner.buildPlan(now, orders, recipes, stock);
        }
    };

    TEST_F(PlannerTest, EqualPriorityUsesInputOrderAndScalesBatch)
    {
        const auto result = plan(4);
        ASSERT_EQ(result.batches.size(), 2u);
        EXPECT_EQ(result.batches[0].order, 8u);
        EXPECT_EQ(result.batches[0].slot.start, 4);
        EXPECT_EQ(result.batches[0].slot.finish, 14);
        EXPECT_EQ(result.batches[0].materials.at(10), 4);
        EXPECT_EQ(result.batches[1].slot.start, 14);
        EXPECT_EQ(result.batches[1].slot.finish, 17);
        EXPECT_TRUE(result.shortages.empty());
        EXPECT_EQ(stock.at(10), 7);
        EXPECT_EQ(plan(4).batches.size(), 2u);
    }

    TEST_F(PlannerTest, PriorityChangeRedistributesLimitedStock)
    {
        stock[10] = 4;
        const auto before = plan();
        ASSERT_EQ(before.batches.size(), 1u);
        EXPECT_EQ(before.batches.front().order, 8u);
        orders[1].changePriority(Priority::Urgent);
        const auto after = plan();
        ASSERT_EQ(after.batches.size(), 1u);
        EXPECT_EQ(after.batches.front().order, 3u);
        EXPECT_EQ(after.shortages.at(8).at(10), 3);
        EXPECT_EQ(orders[0].status(), OrderStatus::New);
        EXPECT_FALSE(orders[0].slot());
    }

    TEST_F(PlannerTest, PostponedUrgentOrderDoesNotBlockAvailableWork)
    {
        orders[0].changePriority(Priority::Urgent);
        plan();
        orders[0].postpone(15);
        EXPECT_FALSE(orders[0].slot());
        const auto result = plan();
        ASSERT_EQ(result.batches.size(), 2u);
        EXPECT_EQ(result.batches[0].order, 3u);
        EXPECT_EQ(result.batches[0].slot.start, 0);
        EXPECT_EQ(result.batches[1].slot.start, 15);
    }

    TEST_F(PlannerTest, ReconsidersPriorityWhenLineBecomesFree)
    {
        orders.emplace_back(4, 2, 1, Priority::Urgent);
        orders.back().postpone(5);
        stock[10] = 10;
        const auto result = plan();
        ASSERT_EQ(result.batches.size(), 3u);
        EXPECT_EQ(result.batches[1].order, 4u);
        EXPECT_EQ(result.batches[1].slot.start, 10);
        EXPECT_EQ(result.batches[2].order, 3u);
    }

    TEST_F(PlannerTest, ShortageDoesNotReserveOtherMaterialsAndRestockRecovers)
    {
        stock.erase(20);
        stock[10] = 4;
        const auto result = plan();
        ASSERT_EQ(result.batches.size(), 1u);
        EXPECT_EQ(result.batches.front().order, 3u);
        EXPECT_EQ(result.shortages.at(8).at(20), 2);
        stock = {{10, 7}, {20, 2}};
        EXPECT_TRUE(plan(6).shortages.empty());
        EXPECT_EQ(orders[0].status(), OrderStatus::Planned);
    }

    TEST_F(PlannerTest, CancellationReleasesTimeAndMaterials)
    {
        stock[10] = 4;
        plan();
        orders[0].cancel();
        const auto result = plan();
        ASSERT_EQ(result.batches.size(), 1u);
        EXPECT_EQ(result.batches.front().order, 3u);
        EXPECT_EQ(result.batches.front().slot.start, 0);
        EXPECT_FALSE(orders[0].slot());
        EXPECT_EQ(orders[0].status(), OrderStatus::Cancelled);
    }

    TEST_F(PlannerTest, RunningBatchIsNotInterruptedOrChargedTwice)
    {
        plan();
        orders[0].startProduction(0);
        orders[1].changePriority(Priority::Urgent);
        stock = {{10, 3}};
        const auto result = plan(2);
        ASSERT_EQ(result.batches.size(), 1u);
        EXPECT_EQ(result.batches.front().slot.start, 10);
        EXPECT_EQ(orders[0].status(), OrderStatus::InProduction);
        orders[0].finishProduction(10);
        EXPECT_EQ(plan(10).batches.size(), 1u);
    }

    TEST_F(PlannerTest, InvalidRecipePreservesPreviousSchedule)
    {
        plan();
        recipes.erase(2);
        EXPECT_THROW(plan(5), NotFoundError);
        ASSERT_TRUE(orders[0].slot());
        EXPECT_EQ(orders[0].slot()->start, 0);
        ASSERT_TRUE(orders[1].slot());
        EXPECT_EQ(orders[1].slot()->start, 10);
    }

    TEST_F(PlannerTest, RejectsInvalidInputs)
    {
        EXPECT_THROW(plan(-1), InvalidArgumentError);
        stock[10] = -1;
        EXPECT_THROW(plan(), InvalidArgumentError);
        stock[10] = 7;
        recipes[1].minutesPerUnit = 0;
        EXPECT_THROW(plan(), InvalidArgumentError);
        recipes[1].minutesPerUnit = 5;
        recipes[1].materialsPerUnit[10] = -1;
        EXPECT_THROW(plan(), InvalidArgumentError);
        recipes[1].materialsPerUnit[10] = 2;
        orders.push_back(orders.front());
        EXPECT_THROW(plan(), InvalidArgumentError);
    }

    TEST_F(PlannerTest, ChecksOverflowBeforeArithmetic)
    {
        EXPECT_THROW(plan(std::numeric_limits<SimTime>::max() - 1), InvalidArgumentError);
        recipes[1].materialsPerUnit[10] = std::numeric_limits<Quantity>::max();
        EXPECT_THROW(plan(), InvalidArgumentError);
        EXPECT_FALSE(orders[0].slot());
    }
}
