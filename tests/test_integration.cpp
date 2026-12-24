#include "core/Enterprise.h"
#include "core/Exceptions.h"
#include "core/JsonRepository.h"

#include <gtest/gtest.h>
#include <filesystem>
#include <limits>
#include <string>

namespace
{
    using namespace pe;

    class EnterpriseFlow : public testing::Test
    {
    protected:
        Enterprise plant;
        JsonRepository input{std::filesystem::path(SAMPLE_DATA_PATH).parent_path() / "acceptance.json"};

        void SetUp() override { plant.load(input); }

        std::vector<Event> history(EventType type, OrderId id) const
        {
            EventFilter filter;
            filter.type = type;
            filter.order = id;
            return plant.events(filter);
        }
    };

    TEST_F(EnterpriseFlow, ValidLargeBatchWaitsForStockAndCanBeCancelled)
    {
        const auto id = plant.createOrder(101, std::numeric_limits<Quantity>::max() / 100,
                                          Priority::Urgent);
        plant.planOrder(id);
        const auto state = plant.snapshot();
        EXPECT_EQ(OrderStatus::New, state.orders.back().status);
        EXPECT_TRUE(state.shortages.count(id));
        plant.cancelOrder(id);
        EXPECT_EQ(OrderStatus::Cancelled, plant.snapshot().orders.back().status);
    }

    TEST_F(EnterpriseFlow, OversizedOrdersCannotBlockPlanningOrCancellation)
    {
        const auto limit = std::numeric_limits<Quantity>::max();
        // Время помещается в SimTime, а расход стали (100 г/шт.) уже нет.
        for (int i = 0; i < 2; ++i)
            EXPECT_THROW(plant.createOrder(101, limit / 100 + 1, Priority::High), InvalidArgumentError);
        EXPECT_THROW(plant.createOrder(101, limit, Priority::Normal), InvalidArgumentError);
        EXPECT_TRUE(plant.events().empty());
        const auto id = plant.createOrder(101, 2, Priority::Urgent);
        ASSERT_EQ(4u, id);
        plant.planOrder(id);
        plant.cancelOrder(id);
        EXPECT_EQ(OrderStatus::Cancelled, plant.snapshot().orders.back().status);
        EXPECT_EQ(OrderStatus::Planned, plant.snapshot().orders.front().status);
    }

    TEST_F(EnterpriseFlow, CreatePlanInspectAndShipNewOrder)
    {
        const auto id = plant.createOrder(101, 2, Priority::Urgent, 6);
        ASSERT_EQ(4u, id);
        auto state = plant.snapshot();
        EXPECT_EQ(OrderStatus::New, state.orders.back().status);
        EXPECT_EQ(6, state.orders.back().deadline);
        EXPECT_EQ(1u, history(EventType::OrderCreated, id).size());
        plant.planOrder(id);
        state = plant.snapshot();
        ASSERT_EQ(2u, state.orders.back().operations.size());
        EXPECT_EQ(0, state.orders.back().operations.front().slot.start);
        EXPECT_EQ(6, state.orders.back().operations.back().slot.finish);
        EXPECT_EQ(200, state.warehouse.materials().at(10).reservedFor(id));
        plant.advance(0);
        plant.advance(0);
        state = plant.snapshot();
        EXPECT_EQ(OrderStatus::InProduction, state.orders.back().status);
        EXPECT_EQ(6800, state.warehouse.materials().at(10).total());
        EXPECT_THROW(plant.checkQuality(id, 0), InvalidOrderStateError);
        plant.advance(6);
        EXPECT_EQ(OrderStatus::QualityCheck, plant.snapshot().orders.back().status);
        EXPECT_EQ(2, plant.checkQuality(id, 0).accepted);
        EXPECT_EQ(2, plant.snapshot().warehouse.productStock(101));
        plant.shipOrder(id);
        EXPECT_EQ(0, plant.snapshot().warehouse.productStock(101));
        EXPECT_EQ(OrderStatus::Shipped, plant.snapshot().orders.back().status);
        EXPECT_THROW(plant.shipOrder(id), InvalidOrderStateError);
        EXPECT_EQ(5u, history(EventType::StatusChanged, id).size());
        EXPECT_EQ(5u, plant.createOrder(102, 1, Priority::Low));
    }

    TEST_F(EnterpriseFlow, LargeAdvanceProcessesBothBatchesAtExactMinutes)
    {
        plant.planOrder(1);
        plant.advance(1000000000);
        const auto first = history(EventType::StatusChanged, 1);
        const auto second = history(EventType::StatusChanged, 2);
        ASSERT_EQ(3u, first.size());
        ASSERT_EQ(3u, second.size());
        EXPECT_EQ(0, first[1].time);
        EXPECT_EQ(150, first[2].time);
        EXPECT_EQ(100, second[1].time);
        EXPECT_EQ(170, second[2].time);
        EXPECT_EQ(0, plant.snapshot().warehouse.materials().at(20).total());
        EXPECT_EQ(50, plant.checkQuality(1, 0).accepted);
        EXPECT_EQ(10, plant.checkQuality(2, 0).accepted);
        plant.shipOrder(1);
        plant.shipOrder(2);
        const auto state = plant.snapshot();
        EXPECT_EQ(0, state.warehouse.productStock(101));
        EXPECT_EQ(0, state.warehouse.productStock(102));
        EXPECT_EQ(OrderStatus::New, state.orders.at(2).status);
    }

    TEST_F(EnterpriseFlow, FailureAndRepairPreserveMinutesAndIssuedMaterials)
    {
        plant.planOrder(1);
        plant.advance(40);
        EXPECT_NE(std::string::npos, plant.statusReport().find("Занят до 100"));
        plant.reportEquipmentFailure(3);
        plant.reportEquipmentFailure(3);
        auto state = plant.snapshot();
        ASSERT_FALSE(state.orders[0].slot);
        EXPECT_EQ(40, state.orders[0].operations.at(0).slot.finish);
        EXPECT_EQ(OrderStatus::InProduction, state.orders[0].status);
        EXPECT_EQ(OrderStatus::New, state.orders[1].status);
        EXPECT_NE(std::string::npos, plant.statusReport().find("нет станка"));
        EventFilter filter;
        filter.equipment = 3;
        filter.order = 1;
        filter.from = filter.until = 40;
        ASSERT_EQ(1u, plant.events(filter).size());
        plant.advance(60);
        plant.repairEquipment(3);
        state = plant.snapshot();
        EXPECT_EQ(170, state.orders[0].slot.value().finish);
        EXPECT_EQ(190, state.orders[1].slot.value().finish);
        EXPECT_NE(std::string::npos, plant.statusReport().find("просрочка 10 мин"));
        plant.advance(190);
        state = plant.snapshot();
        EXPECT_EQ(0, state.warehouse.materials().at(10).total());
        EXPECT_EQ(OrderStatus::QualityCheck, state.orders[1].status);
    }

    TEST_F(EnterpriseFlow, ReprioritizePostponeAndCancelReleaseReservations)
    {
        plant.planOrder(1);
        plant.changePriority(2, Priority::Urgent);
        plant.changePriority(2, Priority::Urgent);
        EXPECT_EQ(1u, history(EventType::PriorityChanged, 2).size());
        auto state = plant.snapshot();
        EXPECT_EQ(50, state.orders[1].slot.value().finish);
        EXPECT_EQ(180, state.orders[0].slot.value().finish);
        plant.postponeOrder(1, 60);
        state = plant.snapshot();
        EXPECT_EQ(160, state.orders[0].deadline);
        EXPECT_EQ(OrderStatus::New, state.orders[0].status);
        EXPECT_EQ(100, state.warehouse.materials().at(10).reservedFor(3));
        EXPECT_EQ(0, state.warehouse.materials().at(10).reservedFor(1));
        plant.cancelOrder(3);
        state = plant.snapshot();
        EXPECT_EQ(OrderStatus::Cancelled, state.orders[2].status);
        EXPECT_EQ(60, state.orders[0].slot.value().start);
        EXPECT_EQ(5000, state.warehouse.materials().at(10).reservedFor(1));
    }

    TEST_F(EnterpriseFlow, PersistentShortageLoggedOnceUntilAmountsChange)
    {
        plant.planOrder(1);
        plant.planOrder(3);
        EXPECT_EQ(1u, history(EventType::MaterialShortage, 3).size());
        EXPECT_NE(std::string::npos, plant.statusReport().find("Сталь 100 г"));
        plant.restockMaterial(10, 100);
        EXPECT_EQ(2u, history(EventType::MaterialShortage, 3).size());
        plant.restockMaterial(20, 2);
        EXPECT_EQ(171, plant.snapshot().orders[2].slot.value().finish);
        EXPECT_EQ(std::string::npos, plant.statusReport().find("не хватает"));
    }

    TEST_F(EnterpriseFlow, DowntimeEndsAutomaticallyOrByExplicitCommand)
    {
        plant.reportEmployeeAbsence(8, 120);
        auto state = plant.snapshot();
        EXPECT_EQ(170, state.orders[0].slot.value().finish);
        EXPECT_EQ(190, state.orders[1].slot.value().finish);
        plant.advance(120);
        EXPECT_TRUE(plant.snapshot().downtime.employeesUntil.empty());
        EXPECT_EQ(EmployeeState::Free, plant.snapshot().employees[1].state());
        plant.pauseEquipment(4);
        EXPECT_FALSE(plant.snapshot().orders[0].slot);
        plant.advance(130);
        plant.resumeEquipment(4);
        EXPECT_EQ(180, plant.snapshot().orders[0].slot.value().finish);
        plant.reportEmployeeAbsence(8);
        EXPECT_NE(std::string::npos, plant.statusReport().find("нет сотрудника"));
        plant.returnEmployee(8);
        plant.advance(180);
        EXPECT_EQ(OrderStatus::QualityCheck, plant.snapshot().orders[0].status);
    }

    TEST_F(EnterpriseFlow, FailureOverridesScheduledReturn)
    {
        plant.pauseEquipment(3, 10);
        plant.reportEquipmentFailure(3);
        plant.advance(20);
        const auto state = plant.snapshot();
        EXPECT_TRUE(state.downtime.equipmentUntil.empty());
        EXPECT_EQ(EquipmentState::Broken, state.equipment[0].state());
        EXPECT_EQ(OrderStatus::New, state.orders[0].status);
        EXPECT_THROW(plant.resumeEquipment(3), EquipmentUnavailableError);
    }

    TEST_F(EnterpriseFlow, PartialAcceptanceAndFullRejectionAreFinal)
    {
        plant.planOrder(1);
        plant.advance(170);
        EXPECT_THROW(plant.checkQuality(1, 51), InvalidArgumentError);
        EXPECT_EQ(49, plant.checkQuality(1, 1).accepted);
        EXPECT_THROW(plant.checkQuality(1, 0), InvalidOrderStateError);
        EXPECT_EQ(49, plant.snapshot().warehouse.productStock(101));
        EXPECT_EQ(1u, history(EventType::Defect, 1).size());
        EXPECT_EQ(1u, history(EventType::QualityChecked, 1).size());
        plant.shipOrder(1);
        EXPECT_EQ(0, plant.snapshot().warehouse.productStock(101));
        EXPECT_TRUE(plant.checkQuality(2, 1).rejected());
        EXPECT_EQ(OrderStatus::Cancelled, plant.snapshot().orders[1].status);
        EXPECT_EQ(0, plant.snapshot().warehouse.productStock(102));
        EXPECT_THROW(plant.shipOrder(2), InvalidOrderStateError);
    }

    TEST_F(EnterpriseFlow, LegacyBusyFlagsDoNotBlockTheRunningOrder)
    {
        plant.load(JsonRepository(SAMPLE_DATA_PATH));
        plant.planOrder(2);
        auto state = plant.snapshot();
        EXPECT_EQ(80, state.orders.at(0).slot.value().finish);
        EXPECT_EQ(120, state.orders.at(1).slot.value().start);
        plant.advance(80);
        const auto report = plant.statusReport();
        const auto machine = report.find("Токарный станок");
        ASSERT_NE(std::string::npos, machine);
        EXPECT_LT(report.find("Свободен", machine), report.find('\n', machine));
        plant.advance(160);
        EXPECT_EQ(OrderStatus::QualityCheck, plant.snapshot().orders.at(1).status);
    }

    TEST_F(EnterpriseFlow, BadCommandsLeaveClockLogAndPlanUnchanged)
    {
        plant.planOrder(1);
        EXPECT_THROW(plant.postponeOrder(1, 0), InvalidArgumentError);
        plant.advance(10);
        const auto before = plant.statusReport();
        const auto count = plant.events().size();
        EXPECT_THROW(plant.createOrder(999, 1, Priority::Low), NotFoundError);
        EXPECT_THROW(plant.createOrder(101, 0, Priority::Low), InvalidArgumentError);
        EXPECT_THROW(plant.createOrder(101, 1, Priority::Low, -1), InvalidArgumentError);
        EXPECT_THROW(plant.planOrder(999), NotFoundError);
        EXPECT_THROW(plant.planOrder(1), InvalidOrderStateError);
        EXPECT_THROW(plant.cancelOrder(1), InvalidOrderStateError);
        EXPECT_THROW(plant.changePriority(1, Priority::Low), InvalidOrderStateError);
        EXPECT_THROW(plant.postponeOrder(1, 90), InvalidOrderStateError);
        EXPECT_THROW(plant.reportEquipmentFailure(999), NotFoundError);
        EXPECT_THROW(plant.repairEquipment(3), EquipmentUnavailableError);
        EXPECT_THROW(plant.pauseEquipment(3, 10), InvalidArgumentError);
        EXPECT_THROW(plant.returnEmployee(8), EquipmentUnavailableError);
        EXPECT_THROW(plant.reportEmployeeAbsence(8, 9), InvalidArgumentError);
        EXPECT_THROW(plant.restockMaterial(10, std::numeric_limits<Quantity>::max()), InvalidArgumentError);
        EXPECT_THROW(plant.load(JsonRepository("missing-directory/no-such-file.json")), StorageError);
        EXPECT_EQ(before, plant.statusReport());
        EXPECT_EQ(count, plant.events().size());
    }
}
