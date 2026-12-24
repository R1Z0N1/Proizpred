#include "core/Enterprise.h"
#include "core/Exceptions.h"
#include "core/Planner.h"
#include "core/JsonRepository.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>

namespace
{
    namespace fs = std::filesystem;
    using namespace pe;

    class RepositoryTest : public testing::Test
    {
    protected:
        fs::path dir;
        fs::path file;

        void SetUp() override
        {
            for (int i = 0; i < 1000; ++i)
            {
                auto path = fs::temp_directory_path() / ("pe_repository_" + std::to_string(i));
                if (fs::create_directory(path))
                {
                    dir = path;
                    file = dir / "state.json";
                    return;
                }
            }
            FAIL() << "Cannot create a temporary directory";
        }

        void TearDown() override
        {
            if (!dir.empty())
                fs::remove_all(dir);
        }
    };

    TEST_F(RepositoryTest, PreservesWaitingReasonsWithoutReplanningOnLoad)
    {
        Enterprise plant;
        plant.load(JsonRepository(fs::path(SAMPLE_DATA_PATH).parent_path() / "acceptance.json"));
        plant.planOrder(1);
        JsonRepository repo(file);
        plant.save(repo);
        Enterprise restored;
        restored.load(repo);
        EXPECT_EQ(plant.statusReport(), restored.statusReport());
        EXPECT_EQ(100, restored.snapshot().shortages.at(3).at(10));
        EXPECT_EQ(plant.events().size(), restored.events().size());
        restored.restockMaterial(10, 100);
        restored.restockMaterial(20, 2);
        EXPECT_TRUE(restored.snapshot().shortages.empty());
        restored.advance(40);
        restored.reportEquipmentFailure(3);
        restored.save(repo);
        plant.load(repo);
        EXPECT_EQ(restored.statusReport(), plant.statusReport());
        EXPECT_TRUE(plant.snapshot().blocked.at(1).noEquipment);
        plant.advance(60);
        plant.repairEquipment(3);
        EXPECT_EQ(170, plant.snapshot().orders[0].slot.value().finish);
    }

    TEST_F(RepositoryTest, ExtraMachineResumesRemainingWorkAndSurvivesReload)
    {
        Enterprise plant;
        plant.load(JsonRepository(fs::path(SAMPLE_DATA_PATH).parent_path() / "acceptance.json"));
        plant.planOrder(1);
        plant.advance(40);
        plant.reportEquipmentFailure(3);
        EnterpriseSetup extra;
        extra.equipment.push_back(EquipmentType::Lathe);
        plant.extend(extra);
        auto state = plant.snapshot();
        EXPECT_EQ(40, state.currentTime);
        EXPECT_EQ(2000, state.warehouse.materials().at(10).total());
        EXPECT_EQ(5u, state.orders[0].operations.at(1).equipment);
        EXPECT_EQ(150, state.orders[0].slot.value().finish);
        const auto before = plant.statusReport();
        extra.products.push_back({"Ошибочное изделие", {{999, 1}}, {{"Шаг", 1,
                                  EquipmentType::Lathe, Qualification::Worker}}});
        EXPECT_THROW(plant.extend(extra), InvalidArgumentError);
        EXPECT_EQ(before, plant.statusReport());
        JsonRepository repo(file);
        plant.save(repo);
        Enterprise loaded;
        loaded.load(repo);
        EXPECT_EQ(before, loaded.statusReport());
    }

    TEST_F(RepositoryTest, DemoFilesRemainReadableAndRoundTrip)
    {
        const auto dirPath = fs::path(SAMPLE_DATA_PATH).parent_path() / "scenarios";
        for (const auto* name : {"start", "queue", "plan", "shift", "quality", "failure", "acceptance"})
        {
            SCOPED_TRACE(name);
            Enterprise original, restored;
            original.load(JsonRepository(dirPath / (std::string(name) + ".json")));
            original.save(JsonRepository(file));
            restored.load(JsonRepository(file));
            EXPECT_EQ(original.statusReport(), restored.statusReport());
        }
    }

    TEST_F(RepositoryTest, InvalidWaitingDetailsDoNotReplaceLastSave)
    {
        Enterprise plant;
        plant.load(JsonRepository(fs::path(SAMPLE_DATA_PATH).parent_path() / "acceptance.json"));
        plant.planOrder(1);
        JsonRepository repo(file);
        plant.save(repo);
        auto state = plant.snapshot();
        state.shortages[3][10] = -1;
        EXPECT_THROW(repo.save(state), StorageError);
        state.shortages.clear();
        state.blocked[3] = {999, true, false};
        EXPECT_THROW(repo.save(state), StorageError);
        EXPECT_EQ(100, repo.load().shortages.at(3).at(10));
    }

    TEST_F(RepositoryTest, SampleRoundTripThroughInterface)
    {
        fs::copy_file(SAMPLE_DATA_PATH, file);
        JsonRepository json(file);
        const IRepository& repo = json;
        const auto sample = repo.load();
        repo.save(sample);
        const auto state = repo.load();
        EXPECT_EQ(state.currentTime, 60);
        ASSERT_EQ(state.orders.size(), 2u);
        const auto& order = state.orders.front();
        EXPECT_EQ(order.id, 1u);
        EXPECT_EQ(order.product, 101u);
        EXPECT_EQ(order.quantity, 25);
        EXPECT_EQ(order.priority, Priority::High);
        EXPECT_EQ(order.status, OrderStatus::InProduction);
        ASSERT_TRUE(order.slot);
        EXPECT_EQ(order.slot->start, 30);
        EXPECT_EQ(order.slot->finish, 80);
        EXPECT_EQ(state.orders.back().earliestStart, 120);
        EXPECT_FALSE(state.orders.back().slot);
    }

    TEST_F(RepositoryTest, CreatesAndReplacesFile)
    {
        JsonRepository repo(file);
        const auto max = std::numeric_limits<Quantity>::max();
        repo.save({max, {{1, 2, max, Priority::Urgent, OrderStatus::New}}});
        const auto loaded = repo.load();
        EXPECT_EQ(loaded.currentTime, max);
        ASSERT_EQ(loaded.orders.size(), 1u);
        EXPECT_EQ(loaded.orders.front().quantity, max);
        repo.save({});
        EXPECT_TRUE(repo.load().orders.empty());
    }

    TEST_F(RepositoryTest, MissingFileAndMissingParent)
    {
        EXPECT_THROW(JsonRepository(file).load(), StorageError);
        EXPECT_THROW(JsonRepository(file / "missing.json").save({}), StorageError);
        EXPECT_FALSE(fs::exists(file));
    }

    TEST_F(RepositoryTest, RejectsDamagedOrIncompleteFile)
    {
        for (const auto* contents : {"", "{", "{}", "null",
             R"({"version":1,"currentTime":0,"orders":[]} garbage)",
             R"({"version":2,"currentTime":0,"orders":[]})",
             R"({"version":1,"currentTime":0,"orders":{}})",
             R"({"version":1,"currentTime":0,"orders":[{}]})",
             R"({"version":1,"currentTime":-1,"orders":[]})",
             R"({"version":1,"currentTime":9223372036854775808,"orders":[]})"})
        {
            SCOPED_TRACE(contents);
            std::ofstream(file) << contents;
            EXPECT_THROW(JsonRepository(file).load(), StorageError);
        }
    }

    TEST_F(RepositoryTest, RejectsInvalidOrderFields)
    {
        const std::string prefix = R"({"version":1,"currentTime":0,"orders":[{)";
        const std::string suffix = R"(,"product":2,"status":"New","earliestStart":0,"slot":null}]})";
        for (const auto* fields : {
            R"("id":4294967296,"quantity":1,"priority":"Low")",
            R"("id":1,"quantity":1.5,"priority":"Low")",
            R"("id":1,"quantity":0,"priority":"Low")",
            R"("id":1,"quantity":1,"priority":"Bad")"})
        {
            SCOPED_TRACE(fields);
            std::ofstream(file) << prefix << fields << suffix;
            EXPECT_THROW(JsonRepository(file).load(), StorageError);
        }
    }

    TEST_F(RepositoryTest, FailedSavePreservesPreviousState)
    {
        JsonRepository repo(file);
        repo.save({42, {}});
        OrderSnapshot order{1, 2, 5, Priority::Normal, OrderStatus::New};
        EXPECT_THROW(repo.save({0, {order, order}}), StorageError);
        order.status = OrderStatus::Planned;
        EXPECT_THROW(repo.save({0, {order}}), StorageError);
        order.slot = SlotSnapshot{20, 10};
        EXPECT_THROW(repo.save({0, {order}}), StorageError);
        const auto busy = dir / "state.json.tmp";
        fs::create_directory(busy);
        EXPECT_THROW(repo.save({}), StorageError);
        EXPECT_TRUE(fs::exists(busy));
        EXPECT_EQ(repo.load().currentTime, 42);
    }

    TEST_F(RepositoryTest, FailedRenameCleansUp)
    {
        fs::create_directory(file);
        EXPECT_THROW(JsonRepository(file).save({}), StorageError);
        EXPECT_TRUE(fs::is_directory(file));
        EXPECT_FALSE(fs::exists(dir / "state.json.tmp"));
    }

    TEST_F(RepositoryTest, ReadsVersionOneAndUpgradesOnSave)
    {
        std::ofstream(file) << R"({
            "version":1,"currentTime":12,"orders":[
                {"id":1,"product":9,"quantity":3,"priority":"Normal","status":"InProduction",
                 "earliestStart":0,"slot":{"start":4,"finish":20}}
            ]})";
        JsonRepository repo(file);
        const auto state = repo.load();
        ASSERT_EQ(state.orders.size(), 1u);
        EXPECT_FALSE(state.orders.front().deadline);
        EXPECT_EQ(state.orders.front().lastProgressTime, 4);
        EXPECT_TRUE(state.products.empty());
        repo.save(state);
        const auto upgraded = repo.load();
        ASSERT_EQ(upgraded.orders.size(), 1u);
        EXPECT_EQ(upgraded.orders.front().product, 9u);
        EXPECT_TRUE(upgraded.orders.front().operations.empty());
    }

    TEST_F(RepositoryTest, RestoresCatalogWarehouseAndResources)
    {
        fs::copy_file(SAMPLE_DATA_PATH, file);
        JsonRepository repo(file);
        auto sample = repo.load();
        sample.warehouse.reserveMaterial(10, 1, 30);
        repo.save(sample);
        auto state = repo.load();
        ASSERT_EQ(state.products.size(), 2u);
        const auto& product = state.products.front();
        EXPECT_EQ(product.name(), "Втулка");
        EXPECT_EQ(product.materialRequired(10, 2), 100);
        ASSERT_EQ(product.route().size(), 1u);
        const auto& step = product.route().front();
        EXPECT_EQ(step.id(), 11u);
        EXPECT_EQ(step.durationMin(), 2);
        EXPECT_EQ(step.requiredEquipmentType(), EquipmentType::Lathe);
        EXPECT_EQ(step.requiredQualification(), Qualification::Worker);
        ASSERT_EQ(state.employees.size(), 2u);
        EXPECT_EQ(state.employees.front().fio(), "Иван Соколов");
        EXPECT_EQ(state.employees.front().qualification(), Qualification::Master);
        EXPECT_EQ(state.employees.front().state(), EmployeeState::Busy);
        EXPECT_EQ(state.employees.back().state(), EmployeeState::Absent);
        ASSERT_EQ(state.equipment.size(), 2u);
        EXPECT_EQ(state.equipment.front().state(), EquipmentState::Busy);
        EXPECT_EQ(state.equipment.back().state(), EquipmentState::Broken);
        EXPECT_EQ(state.equipment.back().type(), EquipmentType::Mill);

        auto& warehouse = state.warehouse;
        const auto& material = warehouse.materials().at(10);
        EXPECT_EQ(material.unit(), "г");
        EXPECT_EQ(material.reservedFor(1), 30);
        EXPECT_EQ(material.reservedFor(2), 1000);
        EXPECT_EQ(warehouse.availableMaterial(10), 3970);
        EXPECT_EQ(warehouse.productStock(101), 4);
        EXPECT_THROW(warehouse.consumeReservedMaterial(10, 1, 31), NotEnoughMaterialError);
        EXPECT_THROW(warehouse.releaseMaterialReservation(10, 3, 1), StorageError);
        warehouse.consumeReservedMaterial(10, 1, 30);
        warehouse.releaseMaterialReservation(10, 2, 50);
        EXPECT_EQ(material.total(), 4970);
        EXPECT_EQ(material.reservedFor(1), 0);
        EXPECT_EQ(material.reservedFor(2), 950);
        EXPECT_EQ(material.reserved(), 950);
    }

    TEST_F(RepositoryTest, InterruptedOrderResumesOnlyRemainingWork)
    {
        struct EmptyWarehouse : WarehouseView
        {
            Quantity available(MaterialId) const override { return 0; }
        } warehouse;
        Planner planner;
        std::vector<Order> orders{{1, 5, 2, Priority::High, 30}};
        const std::map<ProductId, ProductionRoute> routes{
            {5, {{{11, 5, {3}, {7}}}, {}}}
        };
        PlanningResources resources{{{3, {}}}, {{7, {}}}};
        planner.buildPlan(0, orders, routes, warehouse, resources);
        orders.front().startProduction(0);
        resources.equipment.at(3).state = EquipmentState::Broken;
        planner.buildPlan(4, orders, routes, warehouse, resources);
        ASSERT_FALSE(orders.front().slot());

        EnterpriseSnapshot state{4, {orders.front().snapshot()}};
        state.equipment.emplace_back(3, EquipmentType::Lathe);
        state.equipment.front().breakDown();
        state.employees.emplace_back(7, "Оператор", Qualification::Worker);
        JsonRepository repo(file);
        repo.save(state);
        auto loaded = repo.load();
        ASSERT_EQ(loaded.orders.size(), 1u);
        orders = {Order::fromSnapshot(loaded.orders.front())};
        EXPECT_EQ(orders.front().deadline(), 30);
        EXPECT_EQ(orders.front().status(), OrderStatus::InProduction);
        EXPECT_EQ(loaded.orders.front().lastProgressTime, 4);
        EXPECT_FALSE(orders.front().slot());
        ASSERT_EQ(orders.front().operations().size(), 1u);
        EXPECT_EQ(orders.front().operations().front().slot.finish, 4);

        loaded.equipment.at(0).repair();
        resources.equipment.at(3).state = loaded.equipment.at(0).state();
        planner.buildPlan(8, orders, routes, warehouse, resources);
        ASSERT_TRUE(orders.front().slot());
        EXPECT_EQ(orders.front().slot()->finish, 14);
        EXPECT_NO_THROW(orders.front().finishProduction(14));
    }

    TEST_F(RepositoryTest, RepairAfterReloadResumesWorkAndRestoresPendingReservation)
    {
        const auto data = fs::path(SAMPLE_DATA_PATH).parent_path();
        auto state = JsonRepository(data / "acceptance.json").load();
        std::vector<Order> orders;
        for (const auto& snapshot : state.orders)
            orders.push_back(Order::fromSnapshot(snapshot));

        Planner planner;
        planner.buildPlan(0, orders, state.products, state.warehouse, state.equipment, state.employees);
        planner.startProduction(0, orders.at(0), state.products.at(0), state.warehouse);
        state.equipment.at(0).breakDown();
        state.currentTime = 40;
        planner.buildPlan(40, orders, state.products, state.warehouse, state.equipment, state.employees);
        ASSERT_FALSE(orders[0].slot());
        EXPECT_EQ(state.warehouse.materials().at(10).reservedFor(2), 0);
        state.orders.clear();
        for (const auto& order : orders)
            state.orders.push_back(order.snapshot());

        JsonRepository repo(file);
        repo.save(state);
        auto loaded = repo.load();
        std::vector<Order> restored;
        for (const auto& snapshot : loaded.orders)
            restored.push_back(Order::fromSnapshot(snapshot));
        loaded.equipment.at(0).repair();
        planner.buildPlan(60, restored, loaded.products, loaded.warehouse,
                          loaded.equipment, loaded.employees);
        ASSERT_TRUE(restored.at(0).slot());
        EXPECT_EQ(restored[0].slot()->finish, 170);
        EXPECT_EQ(loaded.warehouse.materials().at(10).total(), 2000);
        EXPECT_EQ(loaded.warehouse.materials().at(10).reservedFor(2), 2000);
    }

    TEST_F(RepositoryTest, InvalidReferencesDoNotOverwriteFile)
    {
        fs::copy_file(SAMPLE_DATA_PATH, file);
        JsonRepository repo(file);
        auto state = repo.load();
        state.orders.at(0).operations.at(0).employee = 999;
        EXPECT_THROW(repo.save(state), StorageError);
        state = repo.load();
        state.orders.at(0).operations.at(0).operation = 12;
        EXPECT_THROW(repo.save(state), StorageError);
        state = repo.load();
        state.equipment.emplace_back(5, static_cast<EquipmentType>(99));
        EXPECT_THROW(repo.save(state), StorageError);
        state = repo.load();
        state.warehouse.reserveMaterial(10, 999, 1);
        EXPECT_THROW(repo.save(state), StorageError);
        state = repo.load();
        state.orders.at(0).operations.at(0).slot.finish = 31;
        EXPECT_THROW(repo.save(state), StorageError);
        EXPECT_NO_THROW(repo.load());
    }

    TEST_F(RepositoryTest, RejectsExcessReservationAndUnknownVersion)
    {
        fs::copy_file(SAMPLE_DATA_PATH, file);
        std::ifstream input(file);
        std::string contents((std::istreambuf_iterator<char>(input)), {});
        input.close();
        const auto pos = contents.find("1000");
        ASSERT_NE(pos, std::string::npos);
        contents.replace(pos, 4, "5001");
        std::ofstream(file) << contents;
        EXPECT_THROW(JsonRepository(file).load(), StorageError);
        std::ofstream(file) << R"({"version":99,"currentTime":0,"orders":[]})";
        EXPECT_THROW(JsonRepository(file).load(), StorageError);
    }

    TEST_F(RepositoryTest, ShipsOnlyAcceptedUnitsAfterReload)
    {
        JsonRepository repo(file);
        EnterpriseSnapshot state;
        state.currentTime = 50;
        state.products.emplace_back(101, "Втулка");
        auto batch = Order::fromSnapshot({1, 101, 50, Priority::Normal, OrderStatus::QualityCheck,
                                          0, ProductionSlot{0, 50}});
        const auto decision = batch.checkQuality(1);
        state.warehouse.receiveProduct(batch.product(), decision.accepted);
        state.orders.push_back(batch.snapshot());
        repo.save(state);

        auto loaded = repo.load();
        auto restored = Order::fromSnapshot(loaded.orders.at(0));
        ASSERT_TRUE(restored.quality());
        EXPECT_EQ(restored.quality()->defective, 1);
        EXPECT_EQ(restored.quality()->scrapped, 1);
        EXPECT_EQ(restored.quality()->accepted, 49);
        EXPECT_EQ(loaded.warehouse.productStock(101), 49);
        loaded.warehouse.shipProduct(101, restored.quality()->accepted);
        restored.ship();
        loaded.orders.front() = restored.snapshot();
        repo.save(loaded);
        const auto shipped = repo.load();
        EXPECT_EQ(shipped.warehouse.productStock(101), 0);
        EXPECT_EQ(shipped.orders.at(0).status, OrderStatus::Shipped);
        ASSERT_TRUE(shipped.orders.at(0).quality);
        EXPECT_EQ(shipped.orders.at(0).quality->accepted, 49);
    }

    TEST_F(RepositoryTest, RejectionIsDistinctFromCancellation)
    {
        JsonRepository repo(file);
        auto failed = Order::fromSnapshot({1, 101, 50, Priority::Normal, OrderStatus::QualityCheck,
                                           0, ProductionSlot{0, 50}});
        failed.checkQuality(2);
        Order cancelled(2, 101, 50, Priority::Low);
        cancelled.cancel();
        repo.save({50, {failed.snapshot(), cancelled.snapshot()}});
        auto loaded = repo.load();
        ASSERT_TRUE(loaded.orders.at(0).quality);
        EXPECT_EQ(loaded.orders.at(0).quality->scrapped, 50);
        EXPECT_EQ(loaded.orders.at(0).quality->defective, 2);
        EXPECT_FALSE(loaded.orders.at(1).quality);
        loaded.orders.front().quality->accepted = 48;
        EXPECT_THROW(repo.save(loaded), StorageError);
        EXPECT_TRUE(repo.load().orders.at(0).quality->rejected());
    }

    TEST_F(RepositoryTest, LegacyStockIsWholeButVersionThreeRequiresDecision)
    {
        JsonRepository repo(file);
        std::ofstream(file) << R"({
            "version":1,"currentTime":12,"orders":[
                {"id":1,"product":9,"quantity":3,"priority":"Normal","status":"InStock",
                 "earliestStart":0,"slot":{"start":4,"finish":10}}
            ]})";
        auto state = repo.load();
        ASSERT_TRUE(state.orders.at(0).quality);
        EXPECT_EQ(state.orders.front().quality->accepted, 3);
        EXPECT_EQ(state.orders.front().quality->defective, 0);
        repo.save(state);
        state.orders.front().quality.reset();
        EXPECT_THROW(repo.save(state), StorageError);
        std::ifstream input(file);
        std::string contents((std::istreambuf_iterator<char>(input)), {});
        input.close();
        const auto pos = contents.find("\"accepted\": 3");
        ASSERT_NE(pos, std::string::npos);
        contents.replace(pos, 13, "\"accepted\": 2");
        std::ofstream(file) << contents;
        EXPECT_THROW(repo.load(), StorageError);
    }

    TEST_F(RepositoryTest, EnterpriseResumesWithBothTimersAndDoesNotIssueTwice)
    {
        Enterprise original;
        original.load(JsonRepository(fs::path(SAMPLE_DATA_PATH).parent_path() / "acceptance.json"));
        original.planOrder(1);
        original.advance(40);
        original.pauseEquipment(3, 60);
        original.reportEmployeeAbsence(8, 130);
        JsonRepository repo(file);
        original.save(repo);
        Enterprise restored;
        restored.load(repo);
        EXPECT_EQ(original.events().size(), restored.events().size());
        EXPECT_EQ(40, restored.currentTime());
        EXPECT_EQ(60, restored.snapshot().downtime.equipmentUntil.at(3));
        EXPECT_EQ(130, restored.snapshot().downtime.employeesUntil.at(8));
        for (auto* plant : {&original, &restored})
        {
            plant->advance(50);
            plant->planOrder(2);
            plant->advance(200);
            plant->checkQuality(1, 1);
        }
        EXPECT_EQ(original.statusReport(), restored.statusReport());
        EXPECT_TRUE(restored.snapshot().downtime.equipmentUntil.empty());
        EXPECT_TRUE(restored.snapshot().downtime.employeesUntil.empty());
        restored.save(repo);
        restored.load(repo);
        restored.shipOrder(1);
        EXPECT_EQ(0, restored.snapshot().warehouse.productStock(101));
        EXPECT_THROW(restored.shipOrder(1), InvalidOrderStateError);
    }

    TEST_F(RepositoryTest, BadTimerCannotReplaceValidSave)
    {
        JsonRepository repo(file);
        auto state = JsonRepository(fs::path(SAMPLE_DATA_PATH).parent_path() / "acceptance.json").load();
        repo.save(state);
        state.downtime.employeesUntil[8] = 50;
        EXPECT_THROW(repo.save(state), StorageError);
        state.downtime.employeesUntil.clear();
        state.downtime.equipmentUntil[99] = 50;
        EXPECT_THROW(repo.save(state), StorageError);
        state.downtime.equipmentUntil.clear();
        state.equipment[0].occupy();
        state.downtime.equipmentUntil[3] = 0;
        EXPECT_THROW(repo.save(state), StorageError);
        EXPECT_EQ(EquipmentState::Idle, repo.load().equipment.front().state());
    }

    TEST_F(RepositoryTest, InvalidPlanFilesCannotReplaceCurrentShift)
    {
        const auto folder = fs::path(SAMPLE_DATA_PATH).parent_path() / "scenarios";
        Enterprise plant;
        plant.load(JsonRepository(folder / "start.json"));
        plant.createOrder(101, 2, Priority::High);
        const auto before = plant.statusReport();
        std::ifstream input(folder / "plan.json");
        const std::string plan((std::istreambuf_iterator<char>(input)), {});
        auto reject = [&](const std::string& field, const std::string& replacement) {
            SCOPED_TRACE(field);
            auto text = plan;
            const auto pos = text.find(field);
            ASSERT_NE(std::string::npos, pos);
            text.replace(pos, field.size(), replacement);
            std::ofstream(file) << text;
            EXPECT_THROW(plant.load(JsonRepository(file)), StorageError);
            EXPECT_EQ(before, plant.statusReport());
            EXPECT_EQ(1u, plant.events().size());
        };
        // Заказ №6 уже занимает станок 3 и сотрудника 7 с 0 до 20.
        reject("\"equipment\": 6", "\"equipment\": 3");
        reject("\"employee\": 9", "\"employee\": 7");
        reject("\"quantity\": 5000", "\"quantity\": 4999");
        reject("\"quantity\": 5000", "\"quantity\": 5001");
    }

    TEST_F(RepositoryTest, InvalidBatchCannotEnterQueueFromFile)
    {
        std::ifstream input(fs::path(SAMPLE_DATA_PATH).parent_path() / "acceptance.json");
        std::string text((std::istreambuf_iterator<char>(input)), {});
        const std::string field = "\"quantity\": 50";
        const auto pos = text.find(field);
        ASSERT_NE(std::string::npos, pos);
        text.replace(pos, field.size(), "\"quantity\": 100000000000000000");
        std::ofstream(file) << text;
        EXPECT_THROW(JsonRepository(file).load(), StorageError);
    }

    TEST_F(RepositoryTest, OnlyValidPlansCanReplaceSave)
    {
        Enterprise plant;
        plant.load(JsonRepository(fs::path(SAMPLE_DATA_PATH).parent_path() / "acceptance.json"));
        plant.planOrder(1);
        JsonRepository repo(file);
        plant.save(repo);
        auto state = repo.load();
        // Смежные интервалы на станке допустимы даже в обратном порядке.
        std::swap(state.orders[0], state.orders[1]);
        repo.save(state);
        state.warehouse.releaseMaterialReservation(20, 2, 1);
        EXPECT_THROW(repo.save(state), StorageError);
        state = repo.load();
        state.warehouse.addMaterial(Material(99, "Лишний", "г", 1));
        state.warehouse.reserveMaterial(99, 2, 1);
        EXPECT_THROW(repo.save(state), StorageError);
        EXPECT_EQ(30, repo.load().warehouse.materials().at(20).reservedFor(2));
    }

    TEST_F(RepositoryTest, FailedSecondLaunchRollsBackFirstLaunchAndJournal)
    {
        // Проверяем откат самого advance независимо от входной проверки JSON.
        struct DamagedStorage : IRepository
        {
            mutable EnterpriseSnapshot state;
            EnterpriseSnapshot load() const override { return state; }
            void save(const EnterpriseSnapshot& value) const override { state = value; }
        } repo;
        Enterprise plant;
        plant.load(JsonRepository(fs::path(SAMPLE_DATA_PATH).parent_path() / "acceptance.json"));
        plant.planOrder(1);
        plant.save(repo);
        repo.state.warehouse.releaseMaterialReservation(20, 2, 1);
        plant.load(repo);
        const auto before = plant.statusReport();
        const auto count = plant.events().size();
        EXPECT_THROW(plant.advance(170), NotEnoughMaterialError);
        EXPECT_EQ(count, plant.events().size());
        EXPECT_EQ(0, plant.currentTime());
        EXPECT_EQ(before, plant.statusReport());
    }

    TEST_F(RepositoryTest, RestoresOrderedJournalWithoutDuplicatesAndContinues)
    {
        const JsonRepository example(fs::path(SAMPLE_DATA_PATH).parent_path() / "acceptance.json");
        Enterprise plant;
        plant.load(example);
        plant.planOrder(1);
        plant.advance(40);
        plant.reportEquipmentFailure(3);
        const auto expected = plant.events();
        ASSERT_FALSE(expected.empty());
        JsonRepository repo(file);
        plant.save(repo);

        Enterprise restored;
        restored.load(repo);
        restored.load(repo);
        const auto actual = restored.events();
        ASSERT_EQ(expected.size(), actual.size());
        for (std::size_t i = 0; i < actual.size(); ++i)
        {
            EXPECT_EQ(expected[i].time, actual[i].time);
            EXPECT_EQ(expected[i].type, actual[i].type);
            EXPECT_EQ(expected[i].description, actual[i].description);
            EXPECT_EQ(expected[i].order, actual[i].order);
            EXPECT_EQ(expected[i].equipment, actual[i].equipment);
        }
        EventFilter filter;
        filter.type = EventType::EquipmentFailure;
        filter.equipment = 3;
        filter.order = 1;
        EXPECT_EQ(restored.events(filter).size(), 1u);
        restored.advance(60);
        restored.repairEquipment(3);
        restored.save(repo);
        plant.load(repo);
        EXPECT_GT(plant.events().size(), expected.size());
        EXPECT_EQ(plant.events().size(), restored.events().size());
        plant.load(example);
        EXPECT_TRUE(plant.events().empty());
    }

    TEST_F(RepositoryTest, InvalidJournalCannotReplaceCurrentShift)
    {
        Enterprise plant;
        plant.load(JsonRepository(fs::path(SAMPLE_DATA_PATH).parent_path() / "acceptance.json"));
        plant.planOrder(1);
        const auto report = plant.statusReport();
        const auto before = plant.events();
        ASSERT_FALSE(before.empty());
        JsonRepository repo(file);
        plant.save(repo);
        auto state = repo.load();
        state.journal.append({1, EventType::Downtime, "Событие из будущего"});
        EXPECT_THROW(repo.save(state), StorageError);
        EXPECT_EQ(repo.load().journal.entries().size(), before.size());

        std::ifstream input(file);
        std::string data((std::istreambuf_iterator<char>(input)), {});
        input.close();
        const auto pos = data.find("StatusChanged");
        ASSERT_NE(pos, std::string::npos);
        data.replace(pos, 13, "InvalidEvent");
        std::ofstream(file) << data;
        EXPECT_THROW(plant.load(repo), StorageError);
        EXPECT_EQ(plant.events().size(), before.size());
        EXPECT_EQ(plant.statusReport(), report);
    }
}
