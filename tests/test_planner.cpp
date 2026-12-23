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

    class TestWarehouse final : public WarehouseView
    {
    public:
        MaterialAmounts stock{{10, 4}, {20, 2}};

        Quantity available(MaterialId id) const override
        {
            const auto it = stock.find(id);
            return it == stock.end() ? 0 : it->second;
        }
    };

    class RoutePlannerTest : public testing::Test
    {
    protected:
        Planner planner;
        TestWarehouse warehouse;
        std::vector<Order> orders{{1, 5, 2, Priority::Normal, 30}};
        std::map<ProductId, ProductionRoute> routes{
            // Две детали: обработка 10 минут, затем сборка 6 минут.
            {5, {{{11, 5, {1, 2}, {7, 8}}, {12, 3, {3}, {9}}}, {{10, 2}, {20, 1}}}},
            {6, {{{13, 4, {1}, {7}}}, {}}}
        };
        PlanningResources resources{
            {{1, {}}, {2, {}}, {3, {}}},
            {{7, {}}, {8, {}}, {9, {}}}
        };

        ProductionPlan plan(SimTime now = 0)
        {
            return planner.buildPlan(now, orders, routes, warehouse, resources);
        }

        void start()
        {
            plan();
            orders[0].startProduction(0);
            warehouse.stock.clear(); // Сырьё первой партии выдано.
        }
    };

    TEST_F(RoutePlannerTest, AssignsSequentialOperationsAndScalesMaterials)
    {
        const auto result = plan(3);
        ASSERT_EQ(result.batches.size(), 1u);
        EXPECT_EQ(result.batches[0].materials.at(10), 4);
        ASSERT_EQ(result.operations.size(), 2u);
        const auto& first = result.operations[0];
        EXPECT_EQ(first.order, 1u);
        EXPECT_EQ(first.operation, 11u);
        EXPECT_EQ(first.equipment, 1u);
        EXPECT_EQ(first.employee, 7u);
        EXPECT_EQ(first.slot.start, 3);
        EXPECT_EQ(first.slot.finish, 13);
        EXPECT_EQ(result.operations[1].operation, 12u);
        EXPECT_EQ(result.operations[1].slot.start, 13);
        EXPECT_EQ(result.operations[1].slot.finish, 19);
        ASSERT_TRUE(orders[0].slot());
        EXPECT_EQ(orders[0].slot()->finish, 19);
        EXPECT_EQ(orders[0].status(), OrderStatus::Planned);
    }

    TEST_F(RoutePlannerTest, WarehouseShortageReleasesSlotAndRestockRecovers)
    {
        plan();
        warehouse.stock.erase(20);
        warehouse.stock[10] = 3;
        orders.emplace_back(2, 6, 1, Priority::Low);
        const auto result = plan();
        EXPECT_EQ(result.shortages.at(1).at(20), 2);
        EXPECT_EQ(result.shortages.at(1).at(10), 1);
        ASSERT_EQ(result.operations.size(), 1u);
        EXPECT_EQ(result.operations.front().slot.start, 0);
        EXPECT_TRUE(orders[0].operations().empty());
        EXPECT_EQ(orders[0].status(), OrderStatus::New);
        warehouse.stock = {{20, 2}, {10, 4}};
        EXPECT_TRUE(plan(2).shortages.empty());
        EXPECT_EQ(orders[0].status(), OrderStatus::Planned);
    }

    TEST_F(RoutePlannerTest, FailureMovesOnlyRemainingWorkToBackup)
    {
        start();
        resources.equipment.at(1).state = EquipmentState::Broken;
        const auto result = plan(4);
        EXPECT_TRUE(result.shortages.empty());
        EXPECT_TRUE(result.batches.empty());
        ASSERT_EQ(result.operations.size(), 2u);
        EXPECT_EQ(result.operations[0].equipment, 2u);
        EXPECT_EQ(result.operations[0].slot.start, 4);
        EXPECT_EQ(result.operations[0].slot.finish, 10);
        EXPECT_EQ(result.operations[1].slot.start, 10);
        const auto& history = orders[0].operations();
        ASSERT_EQ(history.size(), 3u);
        EXPECT_EQ(history[0].equipment, 1u);
        EXPECT_EQ(history[0].slot.finish, 4);
        plan(7);
        ASSERT_TRUE(orders[0].slot());
        EXPECT_EQ(orders[0].slot()->finish, 16);
        orders[0].finishProduction(16);
        EXPECT_EQ(orders[0].status(), OrderStatus::QualityCheck);
    }

    TEST_F(RoutePlannerTest, FailureDuringSecondStepWaitsForRepairWithoutRestart)
    {
        start();
        resources.equipment.at(3).state = EquipmentState::Broken;
        const auto interrupted = plan(12);
        EXPECT_TRUE(interrupted.blocked.at(1).noEquipment);
        EXPECT_EQ(interrupted.blocked.at(1).operation, 12u);
        EXPECT_FALSE(orders[0].slot());
        EXPECT_EQ(orders[0].status(), OrderStatus::InProduction);
        EXPECT_THROW(orders[0].finishProduction(16), InvalidOrderStateError);
        EXPECT_TRUE(plan(17).operations.empty());
        resources.equipment.at(3).state = EquipmentState::Idle;
        const auto resumed = plan(20);
        ASSERT_EQ(resumed.operations.size(), 1u);
        EXPECT_EQ(resumed.operations[0].operation, 12u);
        EXPECT_EQ(resumed.operations[0].slot.start, 20);
        EXPECT_EQ(resumed.operations[0].slot.finish, 24);
        EXPECT_THROW(orders[0].finishProduction(23), InvalidOrderStateError);
        orders[0].finishProduction(24);
    }

    TEST_F(RoutePlannerTest, IdleIntervalsDelayOnlyAffectedOperations)
    {
        resources.equipment.at(1).availableFrom = 8;
        resources.equipment.at(2).state = EquipmentState::Busy;
        resources.employees.at(7).state = EmployeeState::Absent;
        resources.employees.at(8).availableFrom = 6;
        resources.employees.at(9).availableFrom = 25;
        const auto result = plan();
        ASSERT_EQ(result.operations.size(), 2u);
        EXPECT_EQ(result.operations[0].equipment, 1u);
        EXPECT_EQ(result.operations[0].employee, 8u);
        EXPECT_EQ(result.operations[0].slot.start, 8);
        EXPECT_EQ(result.operations[1].slot.start, 25);
        EXPECT_EQ(result.operations[1].slot.finish, 31);
    }

    TEST_F(RoutePlannerTest, AbsentEmployeeIsReplacedDuringProduction)
    {
        start();
        resources.employees.at(7).state = EmployeeState::Absent;
        resources.employees.at(8).availableFrom = 9;
        const auto result = plan(5);
        ASSERT_EQ(result.operations.size(), 2u);
        EXPECT_EQ(result.operations[0].employee, 8u);
        EXPECT_EQ(result.operations[0].slot.start, 9);
        EXPECT_EQ(result.operations[0].slot.finish, 14);
        EXPECT_EQ(result.operations[1].slot.finish, 20);
    }

    TEST_F(RoutePlannerTest, MissingLaterResourceDoesNotReserveEarlierWork)
    {
        resources.employees.erase(9);
        orders.emplace_back(2, 6, 1, Priority::Low);
        const auto result = plan();
        EXPECT_TRUE(result.blocked.at(1).noEmployee);
        EXPECT_EQ(result.blocked.at(1).operation, 12u);
        EXPECT_FALSE(orders[0].slot());
        ASSERT_EQ(result.operations.size(), 1u);
        EXPECT_EQ(result.operations.front().order, 2u);
        EXPECT_EQ(result.operations.front().slot.start, 0);
    }

    TEST_F(RoutePlannerTest, IndependentBatchesOverlapButSharedEmployeeAndMachineDoNot)
    {
        routes[7] = {{{14, 3, {2}, {8}}}, {}};
        routes[8] = {{{15, 2, {3}, {7}}}, {}};
        orders.emplace_back(2, 7, 1, Priority::Low);
        orders.emplace_back(3, 8, 1, Priority::Low);
        orders.emplace_back(4, 6, 1, Priority::Low);
        const auto result = plan();
        ASSERT_EQ(result.operations.size(), 5u);
        EXPECT_EQ(result.operations[0].slot.start, 0);
        EXPECT_EQ(result.operations[1].slot.start, 0);
        for (const auto& a : result.operations)
        {
            for (const auto& b : result.operations)
            {
                if (&a == &b || a.slot.finish <= b.slot.start || b.slot.finish <= a.slot.start)
                    continue;
                EXPECT_NE(a.equipment, b.equipment);
                EXPECT_NE(a.employee, b.employee);
                EXPECT_NE(a.order, b.order);
            }
        }
    }

    TEST_F(RoutePlannerTest, PriorityThenDeadlineThenQueueAndPostponement)
    {
        orders = {{1, 6, 1, Priority::Normal, 50}, {2, 6, 1, Priority::Normal, 20}};
        EXPECT_EQ(plan().operations.at(0).order, 2u);
        orders[0].changePriority(Priority::High);
        EXPECT_TRUE(orders[0].operations().empty());
        EXPECT_EQ(plan().operations.at(0).order, 1u);
        orders[0].postpone(9);
        const auto result = plan();
        ASSERT_EQ(result.operations.size(), 2u);
        EXPECT_EQ(result.operations[0].order, 2u);
        EXPECT_EQ(result.operations[1].slot.start, 9);
        orders[0].cancel();
        EXPECT_TRUE(orders[0].operations().empty());
        EXPECT_EQ(plan().operations.size(), 1u);
    }

    TEST_F(RoutePlannerTest, ReplanProtectsRunningStepAndRejectsTimeReversal)
    {
        start();
        orders.emplace_back(2, 6, 1, Priority::Urgent);
        const auto result = plan(4);
        ASSERT_EQ(result.batches.size(), 1u);
        EXPECT_EQ(result.batches.front().slot.start, 10);
        EXPECT_THROW(plan(3), InvalidOrderStateError);
        EXPECT_EQ(orders[0].operations().at(0).slot.finish, 10);
    }

    TEST_F(RoutePlannerTest, InvalidDataDoesNotPartiallyUpdateOrders)
    {
        plan();
        warehouse.stock[10] = -1;
        EXPECT_THROW(plan(1), InvalidArgumentError);
        warehouse.stock[10] = 4;
        routes.at(5).steps[1].minutesPerUnit = 0;
        EXPECT_THROW(plan(2), InvalidArgumentError);
        routes.at(5).steps[1].minutesPerUnit = 3;
        EXPECT_THROW(plan(std::numeric_limits<SimTime>::max() - 12), InvalidArgumentError);
        ASSERT_TRUE(orders[0].slot());
        EXPECT_EQ(orders[0].slot()->start, 0);
        EXPECT_EQ(orders[0].operations().at(1).slot.finish, 16);
    }

    TEST_F(RoutePlannerTest, SimultaneousStartsPreservePriorityInBothLists)
    {
        routes[7] = {{{14, 3, {2}, {8}}}, {}};
        orders.emplace_back(2, 7, 1, Priority::Urgent);
        const auto result = plan();
        ASSERT_EQ(result.batches.size(), 2u);
        EXPECT_EQ(result.batches[0].slot.start, result.batches[1].slot.start);
        EXPECT_EQ(result.batches[0].order, 2u);
        EXPECT_EQ(result.operations.at(0).order, result.batches[0].order);
    }

    TEST_F(RoutePlannerTest, UrgentArrivalAtStartCannotDisplaceStartedBatch)
    {
        start();
        orders.emplace_back(2, 6, 1, Priority::Urgent);
        const auto result = plan(0);
        ASSERT_EQ(result.batches.size(), 1u);
        EXPECT_EQ(result.batches.front().slot.start, 10);
        EXPECT_EQ(orders[0].operations().at(0).equipment, 1u);
        EXPECT_EQ(orders[0].operations().at(0).slot.start, 0);
    }

    TEST_F(RoutePlannerTest, FailureAtStartDoesNotCreateZeroLengthSegment)
    {
        start();
        resources.equipment.at(1).state = EquipmentState::Broken;
        resources.equipment.at(2).state = EquipmentState::Broken;
        EXPECT_TRUE(plan(0).operations.empty());
        EXPECT_TRUE(orders[0].operations().empty());
        EXPECT_THROW(orders[0].finishProduction(16), InvalidOrderStateError);
        resources.equipment.at(2).state = EquipmentState::Idle;
        const auto result = plan(10);
        ASSERT_EQ(result.operations.size(), 2u);
        EXPECT_EQ(result.operations[0].slot.start, 10);
        EXPECT_EQ(result.operations[0].slot.finish, 20);
    }

    TEST_F(RoutePlannerTest, LimitedStockIsAllocatedOnceInPriorityOrder)
    {
        orders.emplace_back(2, 5, 2, Priority::High);
        const auto result = plan();
        ASSERT_EQ(result.batches.size(), 1u);
        EXPECT_EQ(result.batches.front().order, 2u);
        EXPECT_EQ(result.shortages.at(1).at(10), 4);
        EXPECT_EQ(result.shortages.at(1).at(20), 2);
        EXPECT_EQ(warehouse.stock.at(10), 4);
        EXPECT_EQ(warehouse.stock.at(20), 2);
    }
}
