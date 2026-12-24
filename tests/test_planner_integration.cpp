#include "core/Exceptions.h"
#include "core/JsonRepository.h"
#include "core/Planner.h"
#include <gtest/gtest.h>
#include <algorithm>
#include <filesystem>

namespace pe
{
    // Настоящие справочники и партии из контрольного примера (docs/rules.md, раздел 6).
    class PlannerIntegration : public testing::Test
    {
    protected:
        Planner planner;
        EnterpriseSnapshot state;
        std::vector<Order> orders;

        void SetUp() override
        {
            const auto data = std::filesystem::path(SAMPLE_DATA_PATH).parent_path();
            state = JsonRepository(data / "acceptance.json").load();
            for (const auto& snapshot : state.orders)
                orders.push_back(Order::fromSnapshot(snapshot));
            ASSERT_EQ(orders.size(), 3u);
        }

        ProductionPlan plan(SimTime now = 0, const ResourceDowntime& downtime = {})
        {
            return planner.buildPlan(now, orders, state.products, state.warehouse,
                                     state.equipment, state.employees, downtime);
        }

        const Material& steel() const { return state.warehouse.materials().at(10); }
        const Material& oil() const { return state.warehouse.materials().at(20); }
    };

    TEST_F(PlannerIntegration, BuildsRoutesAndReservesOnlyCompleteBatches)
    {
        const auto result = plan();
        ASSERT_EQ(result.batches.size(), 2u);
        ASSERT_EQ(result.operations.size(), 4u);
        const auto& first = orders[0].operations();
        const auto& second = orders[1].operations();
        ASSERT_EQ(first.size(), 2u);
        ASSERT_EQ(second.size(), 2u);
        EXPECT_EQ(first[0].operation, 11u);
        EXPECT_EQ(first[0].equipment, 3u);
        EXPECT_EQ(first[0].employee, 7u);
        EXPECT_EQ(first[0].slot.start, 0);
        EXPECT_EQ(first[0].slot.finish, 100);
        EXPECT_EQ(first[1].equipment, 4u);
        EXPECT_EQ(first[1].employee, 8u);
        EXPECT_EQ(first[1].slot.start, 100);
        EXPECT_EQ(first[1].slot.finish, 150);
        EXPECT_EQ(second[0].slot.start, 100);
        EXPECT_EQ(second[0].slot.finish, 130);
        EXPECT_EQ(second[1].slot.start, 150);
        EXPECT_EQ(second[1].slot.finish, 170);
        EXPECT_EQ(steel().total(), 7000);
        EXPECT_EQ(steel().reservedFor(1), 5000);
        EXPECT_EQ(steel().reservedFor(2), 2000);
        EXPECT_EQ(oil().reservedFor(1), 100);
        EXPECT_EQ(oil().reservedFor(2), 30);
        EXPECT_EQ(orders[2].status(), OrderStatus::New);
        EXPECT_EQ(result.shortages.at(3).at(10), 100);
        EXPECT_EQ(result.shortages.at(3).at(20), 2);
    }

    TEST_F(PlannerIntegration, ReplansWithoutDoubleReservationAndUsesRestock)
    {
        plan();
        EXPECT_EQ(plan().batches.size(), 2u);
        EXPECT_EQ(steel().reserved(), 7000);
        EXPECT_EQ(oil().reserved(), 130);
        state.warehouse.addMaterialStock(10, 100);
        state.warehouse.addMaterialStock(20, 2);
        EXPECT_TRUE(plan().shortages.empty());
        const auto& steps = orders[2].operations();
        ASSERT_EQ(steps.size(), 2u);
        EXPECT_EQ(steps[0].slot.start, 130);
        EXPECT_EQ(steps[0].slot.finish, 132);
        EXPECT_EQ(steps[1].slot.start, 170);
        EXPECT_EQ(steps[1].slot.finish, 171);
        EXPECT_EQ(steel().reservedFor(3), 100);
        EXPECT_EQ(oil().reservedFor(3), 2);
    }

    TEST_F(PlannerIntegration, PostponementReallocatesBothMaterials)
    {
        plan();
        orders[0].postpone(60);
        const auto result = plan();
        EXPECT_EQ(result.shortages.at(1).at(10), 100);
        EXPECT_EQ(result.shortages.at(1).at(20), 2);
        EXPECT_EQ(steel().reservedFor(1), 0);
        EXPECT_EQ(oil().reservedFor(1), 0);
        EXPECT_EQ(steel().reservedFor(3), 100);
        EXPECT_EQ(oil().reservedFor(3), 2);
        ASSERT_TRUE(orders[1].slot());
        EXPECT_EQ(orders[1].slot()->start, 0);
        EXPECT_EQ(orders[0].deadline(), 160);
    }

    TEST_F(PlannerIntegration, PriorityAndCancellationKeepOtherReservations)
    {
        plan();
        orders[1].changePriority(Priority::Urgent);
        plan();
        ASSERT_TRUE(orders[0].slot());
        ASSERT_TRUE(orders[1].slot());
        EXPECT_EQ(orders[1].slot()->finish, 50);
        EXPECT_EQ(orders[0].slot()->finish, 180);
        orders[1].cancel();
        plan();
        EXPECT_EQ(steel().reservedFor(2), 0);
        EXPECT_EQ(oil().reservedFor(2), 0);
        EXPECT_EQ(steel().reservedFor(1), 5000);
        EXPECT_EQ(steel().reservedFor(3), 100);
        EXPECT_EQ(orders[1].status(), OrderStatus::Cancelled);
    }

    TEST_F(PlannerIntegration, LeavesUnrelatedOrdersAndPartialStockUntouched)
    {
        state.warehouse.reserveMaterial(20, 99, 40);
        const auto result = plan();
        EXPECT_EQ(result.shortages.at(1).at(20), 10);
        EXPECT_EQ(steel().reservedFor(1), 0);
        EXPECT_EQ(steel().reservedFor(2), 2000);
        EXPECT_EQ(oil().reservedFor(99), 40);
        plan();
        EXPECT_EQ(oil().reservedFor(99), 40);
        EXPECT_EQ(oil().available(), 58);
    }

    TEST_F(PlannerIntegration, LaunchConsumesOnceAndProductionCanReachShipment)
    {
        plan();
        planner.startProduction(0, orders[0], state.products[0], state.warehouse);
        EXPECT_EQ(steel().total(), 2000);
        EXPECT_EQ(oil().total(), 30);
        EXPECT_EQ(steel().reservedFor(1), 0);
        EXPECT_EQ(steel().reservedFor(2), 2000);
        EXPECT_THROW(planner.startProduction(0, orders[0], state.products[0], state.warehouse),
                     InvalidOrderStateError);
        plan(40);
        EXPECT_EQ(steel().total(), 2000);
        EXPECT_EQ(steel().reservedFor(2), 2000);
        planner.startProduction(100, orders[1], state.products[1], state.warehouse);
        EXPECT_EQ(steel().total(), 0);
        EXPECT_EQ(oil().total(), 0);
        orders[0].finishProduction(150);
        orders[1].finishProduction(170);
        for (auto& order : orders)
        {
            if (order.status() != OrderStatus::QualityCheck)
                continue;
            const auto quality = order.checkQuality(0);
            state.warehouse.receiveProduct(order.product(), quality.accepted);
            state.warehouse.shipProduct(order.product(), quality.accepted);
            order.ship();
            EXPECT_EQ(state.warehouse.productStock(order.product()), 0);
        }
        EXPECT_EQ(orders[0].status(), OrderStatus::Shipped);
        EXPECT_EQ(orders[1].status(), OrderStatus::Shipped);
    }

    TEST_F(PlannerIntegration, BrokenMachineResumesRemainingMinutesAfterRepair)
    {
        plan();
        planner.startProduction(0, orders[0], state.products[0], state.warehouse);
        state.equipment[0].breakDown();
        const auto stopped = plan(40);
        EXPECT_TRUE(stopped.blocked.at(1).noEquipment);
        EXPECT_FALSE(orders[0].slot());
        EXPECT_EQ(steel().reservedFor(2), 0);
        EXPECT_EQ(orders[0].operations().at(0).slot.finish, 40);
        state.equipment[0].repair();
        plan(60);
        const auto& resumed = orders[0].operations().at(1);
        EXPECT_EQ(resumed.slot.start, 60);
        EXPECT_EQ(resumed.slot.finish, 120);
        ASSERT_TRUE(orders[0].slot());
        ASSERT_TRUE(orders[1].slot());
        EXPECT_EQ(orders[0].slot()->finish, 170);
        EXPECT_EQ(orders[1].slot()->finish, 190);
        EXPECT_EQ(steel().total(), 2000);
        EXPECT_EQ(steel().reservedFor(2), 2000);
    }

    TEST_F(PlannerIntegration, KnownDowntimeDelaysOnlyAffectedSteps)
    {
        ResourceDowntime downtime;
        downtime.employeesUntil[8] = 120;
        plan(0, downtime);
        EXPECT_EQ(orders[0].operations().at(0).slot.start, 0);
        EXPECT_EQ(orders[0].operations().at(1).slot.start, 120);
        EXPECT_EQ(orders[0].operations().at(1).slot.finish, 170);
        EXPECT_EQ(orders[1].operations().at(0).slot.start, 100);
        EXPECT_EQ(orders[1].operations().at(1).slot.finish, 190);
        downtime.equipmentUntil[3] = 20;
        plan(0, downtime);
        EXPECT_EQ(orders[0].operations().at(0).slot.start, 20);
    }

    TEST_F(PlannerIntegration, FiltersTypeAndQualificationAndUsesSmallestSuitableId)
    {
        state.employees.emplace_back(1, "Ученик", Qualification::Apprentice);
        state.employees.emplace_back(6, "Мастер", Qualification::Master);
        state.equipment.emplace_back(1, EquipmentType::Press);
        state.equipment.emplace_back(2, EquipmentType::Lathe);
        std::reverse(state.employees.begin(), state.employees.end());
        plan();
        const auto& first = orders[0].operations().at(0);
        EXPECT_EQ(first.equipment, 2u);
        EXPECT_EQ(first.employee, 6u);
        state.equipment.back().occupy();
        state.employees.front().markAbsent();
        plan();
        EXPECT_EQ(orders[0].operations().at(0).equipment, 3u);
        EXPECT_EQ(orders[0].operations().at(0).employee, 7u);
        state.employees[2].occupy(); // Второй мастер теперь тоже недоступен.
        EXPECT_TRUE(plan().blocked.at(1).noEmployee);
        EXPECT_EQ(steel().reserved(), 0);
    }

    TEST_F(PlannerIntegration, InvalidCatalogOrResourceDoesNotDestroyPreviousPlan)
    {
        plan();
        ResourceDowntime downtime;
        downtime.employeesUntil[99] = 10;
        EXPECT_THROW(plan(0, downtime), NotFoundError);
        state.products[1].addMaterial(99, 1);
        EXPECT_THROW(plan(5), NotFoundError);
        EXPECT_EQ(orders[0].operations().at(0).slot.start, 0);
        EXPECT_EQ(steel().reservedFor(1), 5000);
        EXPECT_EQ(steel().reservedFor(2), 2000);
        state.equipment.emplace_back(3, EquipmentType::Mill);
        EXPECT_THROW(plan(), InvalidArgumentError);
    }

    TEST_F(PlannerIntegration, FailedLaunchDoesNotConsumeAnyMaterial)
    {
        plan();
        state.warehouse.releaseMaterialReservation(20, 1, 1);
        EXPECT_THROW(planner.startProduction(0, orders[0], state.products[0], state.warehouse),
                     NotEnoughMaterialError);
        EXPECT_EQ(orders[0].status(), OrderStatus::Planned);
        EXPECT_EQ(steel().total(), 7000);
        EXPECT_EQ(steel().reservedFor(1), 5000);
        EXPECT_EQ(oil().reservedFor(1), 99);
    }

    TEST_F(PlannerIntegration, TimedReturnDoesNotImplicitlyRepairBrokenEquipment)
    {
        state.employees[1].markAbsent();
        state.equipment[0].occupy();
        ResourceDowntime downtime;
        downtime.employeesUntil[8] = 120;
        downtime.equipmentUntil[3] = 10;
        plan(0, downtime);
        EXPECT_EQ(orders[0].operations().at(0).slot.start, 10);
        EXPECT_EQ(orders[0].operations().at(1).slot.start, 120);
        EXPECT_EQ(state.employees[1].state(), EmployeeState::Absent);
        EXPECT_EQ(state.equipment[0].state(), EquipmentState::Busy);
        state.equipment[0].breakDown();
        const auto result = plan(0, downtime);
        EXPECT_TRUE(result.blocked.at(1).noEquipment);
        EXPECT_EQ(steel().reserved(), 0);
    }

    TEST_F(PlannerIntegration, RefusesWrongProductAndChangedSpecification)
    {
        plan();
        EXPECT_THROW(planner.startProduction(0, orders[0], state.products[1], state.warehouse),
                     InvalidArgumentError);
        state.products[0].addMaterial(10, 90);
        EXPECT_THROW(planner.startProduction(0, orders[0], state.products[0], state.warehouse),
                     InvalidOrderStateError);
        EXPECT_EQ(steel().total(), 7000);
        EXPECT_EQ(steel().reservedFor(1), 5000);
        EXPECT_EQ(oil().reservedFor(1), 100);
        EXPECT_EQ(orders[0].status(), OrderStatus::Planned);
    }

    TEST_F(PlannerIntegration, CompletionCannotGoBackBeforeLastReplan)
    {
        plan();
        planner.startProduction(0, orders[0], state.products[0], state.warehouse);
        plan(160);
        EXPECT_THROW(orders[0].finishProduction(150), InvalidArgumentError);
        EXPECT_EQ(orders[0].status(), OrderStatus::InProduction);
        EXPECT_NO_THROW(orders[0].finishProduction(160));
    }
}
