#include "ConsoleUi.h"
#include "core/Enterprise.h"
#include "core/Exceptions.h"
#include "core/JsonRepository.h"

#include <gtest/gtest.h>
#include <filesystem>
#include <sstream>
#include <string>

namespace
{
    namespace fs = std::filesystem;
    using namespace pe;

    class ConsoleUiTest : public testing::Test
    {
    protected:
        Enterprise plant;
        const fs::path data = fs::path(SAMPLE_DATA_PATH).parent_path() / "acceptance.json";

        void SetUp() override { plant.load(JsonRepository(data)); }

        std::string run(const std::string& script, const std::string& file = {})
        {
            std::istringstream input(script);
            std::ostringstream output;
            ConsoleUi(plant, input, output).run(file);
            return output.str();
        }
    };

    // Один материал, станок, сотрудник, изделие и одна операция.
    const std::string setupFields = "\nСталь\nг\n1000\n\n1\n\nАнна Петрова\n2\n"
                              "\nВтулка\n100\n\nТочение\n2\n1\n2\n";

    const auto setup = "3\n5\n" + setupFields;

    TEST_F(ConsoleUiTest, HomeShowsOnlyFiveSectionsAndExit)
    {
        const auto home = run("0\n");
        EXPECT_NE(home.find("1. Производство\n  2. Ресурсы\n  3. Данные\n  4. Предприятие\n  5. Просмотр\n"), std::string::npos);
        EXPECT_EQ(home.find("6. "), std::string::npos);
        EXPECT_EQ(home.find("Контроль качества"), std::string::npos);
        EXPECT_EQ(home.find("Сохранить смену"), std::string::npos);
    }

    TEST_F(ConsoleUiTest, NavigationStaysInsideSelectedSection)
    {
        const auto text = run("6\n2\n8\n?\n0\n5\n0\n0\n");
        EXPECT_NE(text.find("Выберите раздел от 1 до 5"), std::string::npos);
        EXPECT_NE(text.find("Неизвестная команда"), std::string::npos);
        EXPECT_NE(text.find("7. Пополнить сырьё"), std::string::npos);
        EXPECT_NE(text.find("4. Статистика"), std::string::npos);
        EXPECT_EQ(text.find("Контроль качества"), std::string::npos);
        EXPECT_NE(text.find("Главное меню"), text.rfind("Главное меню"));
        EXPECT_TRUE(plant.events().empty());
    }

    TEST_F(ConsoleUiTest, UnknownProductRetriesBeforeAskingForQuantity)
    {
        const auto text = run("1\n2\n1\n\nabc\n102\n2\n3\n\n0\n0\n1\n");
        EXPECT_NE(text.find("№102  Ось"), std::string::npos);
        const auto error = text.find("Вид продукции №1 не найден");
        ASSERT_NE(error, std::string::npos);
        EXPECT_LT(text.find("Номер изделия", error), text.find("Количество изделий"));
        const auto state = plant.snapshot();
        ASSERT_EQ(state.orders.size(), 4u);
        EXPECT_EQ(state.orders.back().product, 102u);
        EXPECT_EQ(state.orders.back().quantity, 2);
    }

    TEST_F(ConsoleUiTest, InvalidProductCanBeCancelledBackToProduction)
    {
        const auto text = run("1\n2\n999\n/\n0\n0\n");
        EXPECT_EQ(text.find("Количество изделий"), std::string::npos);
        EXPECT_NE(text.find("1. Отчёт и план"), text.rfind("1. Отчёт и план"));
        EXPECT_TRUE(plant.events().empty());
        EXPECT_EQ(plant.snapshot().orders.size(), 3u);
    }

    TEST_F(ConsoleUiTest, StartupRequiresDataAndOffersHelpBeforeCommands)
    {
        plant = Enterprise{};
        const auto text = run("?\n9\n1\n3\n/\n0\n");
        EXPECT_NE(text.find("НАЧАЛО РАБОТЫ"), std::string::npos);
        EXPECT_NE(text.find("ПАМЯТКА ДИСПЕТЧЕРА"), std::string::npos);
        EXPECT_NE(text.find("Нет учебного файла"), std::string::npos);
        EXPECT_NE(text.find("Ввод отменён"), std::string::npos);
        EXPECT_EQ(text.find("Главное меню"), std::string::npos);
        EXPECT_TRUE(plant.snapshot().products.empty());
    }

    TEST_F(ConsoleUiTest, SavesByNameAndPicksByNumberWithoutTypingPaths)
    {
        fs::path dir;
        for (int i = 0; i < 1000; ++i)
        {
            const auto path = fs::temp_directory_path() / ("pe_menu_start_" + std::to_string(i));
            if (fs::create_directory(path)) { dir = path; break; }
        }
        ASSERT_FALSE(dir.empty());
        const auto example = dir / "start.json";
        fs::copy_file(data, example);
        Enterprise empty;
        std::istringstream input("1\n1\n3\n1\n4\n40\n0\n3\n3\nstart\n3\nУтро\n0\n0\n");
        std::ostringstream output;
        ConsoleUi(empty, input, output).run({}, example.u8string());
        EXPECT_NE(output.str().find("Это учебный пример"), std::string::npos);
        EXPECT_EQ(JsonRepository(example).load().currentTime, 0);
        const auto saved = dir / fs::u8path("Утро.json");
        EXPECT_TRUE(fs::exists(saved));
        Enterprise reopened;
        std::istringstream choose("2\n99\n2\n1\n0\n");
        ConsoleUi(reopened, choose, output).run({}, example.u8string());
        EXPECT_NE(output.str().find("Такого номера"), std::string::npos);
        EXPECT_EQ(reopened.currentTime(), 40);
        fs::remove(saved);
        fs::remove(example);
        fs::remove(dir);
    }

    TEST_F(ConsoleUiTest, CreateEnterpriseWithoutFileAndShipFirstBatch)
    {
        plant = Enterprise{};
        const auto text = run("3\n" + setupFields + "1\n1\n2\n1\n5\n2\n\n3\n1\n4\n10\n8\n1\n0\n9\n1\n0\n");
        EXPECT_NE(std::string::npos, text.find("Предприятие создано"));
        EXPECT_EQ(std::string::npos, text.find("Ошибка"));
        const auto state = plant.snapshot();
        ASSERT_EQ(1u, state.orders.size());
        EXPECT_EQ(OrderStatus::Shipped, state.orders[0].status);
        EXPECT_EQ(500, state.warehouse.availableMaterial(1));
        EXPECT_EQ(10, state.currentTime);
    }

    TEST_F(ConsoleUiTest, DiscardOrInterruptSetupKeepsProductionAndLog)
    {
        run("1\n3\n1\n4\n40\n0\n");
        const auto before = plant.statusReport();
        const auto events = plant.events().size();
        run(setup + "0\n0\n");
        run("3\n5\n\nСталь\n/\n0\n");
        run("3\n5\n\nСталь\nг\n");
        EXPECT_EQ(before, plant.statusReport());
        EXPECT_EQ(events, plant.events().size());
        run(setup + "1\n0\n");
        EXPECT_EQ(0, plant.currentTime());
        EXPECT_TRUE(plant.events().empty());
        EXPECT_TRUE(plant.snapshot().orders.empty());
    }

    TEST_F(ConsoleUiTest, WizardRetriesFieldsAndBuildsMultiStepRoute)
    {
        const auto text = run("3\n5\nabc\n2\n\nСталь\nг\n-1\n500\nМасло\nмл\n100\n"
                              "2\n1\n2\n\nИван\n3\n\nОсь\n0\n0\n100\n2\n2\n"
                              "Точение\n0\n2\n3\n1\n2\nФрезерование\n1\n2\n3\n"
                              "1\n0\n1\n2\n1\n3\n2\n\n3\n1\n4\n9\n0\n");
        EXPECT_NE(std::string::npos, text.find("Такого станка нет"));
        const auto state = plant.snapshot();
        ASSERT_EQ(1u, state.orders.size());
        EXPECT_EQ(2u, state.orders[0].operations.size());
        EXPECT_EQ(OrderStatus::QualityCheck, state.orders[0].status);
        EXPECT_EQ(200, state.warehouse.availableMaterial(1));
        EXPECT_EQ(94, state.warehouse.availableMaterial(2));
    }

    TEST_F(ConsoleUiTest, InvalidSetupCannotReplaceExistingEnterprise)
    {
        EnterpriseSetup draft;
        draft.materials.push_back({"Сталь", "г", 100});
        draft.equipment.push_back(EquipmentType::Lathe);
        draft.employees.push_back({"Иван", Qualification::Worker});
        draft.products.push_back({"Ось", {{1, 1}}, {{"Резка", 1, EquipmentType::Mill, Qualification::Worker}}});
        const auto before = plant.statusReport();
        EXPECT_THROW(plant.create(draft), InvalidArgumentError);
        draft.equipment[0] = EquipmentType::Mill;
        draft.employees[0].qualification = Qualification::Apprentice;
        EXPECT_THROW(plant.create(draft), InvalidArgumentError);
        draft.products[0].materials = {{99, 2}};
        EXPECT_THROW(plant.create(draft), InvalidArgumentError);
        EXPECT_EQ(before, plant.statusReport());
    }

    TEST_F(ConsoleUiTest, ExtendCatalogAndProduceNewItemWithoutReset)
    {
        const auto text = run("4\n2\nЛатунь\nг\n500\n3\n3\n4\nАнна\n3\n"
                              "5\nШайба\n0\n0\n10\n\nШтамповка\n1\n3\n1\n1\n"
                              "0\n1\n2\n103\n10\n4\n\n3\n4\n4\n10\n8\n4\n0\n9\n4\n0\n5\n4\n0\n0\n1\n");
        EXPECT_EQ(std::string::npos, text.find("Ошибка"));
        EXPECT_NE(std::string::npos, text.find("№21  Латунь"));
        EXPECT_NE(std::string::npos, text.find("№5  Пресс"));
        EXPECT_NE(std::string::npos, text.find("№9  Анна"));
        EXPECT_NE(std::string::npos, text.find("№23  Штамповка"));
        EXPECT_NE(std::string::npos, text.find("Отгружено 10"));
        const auto state = plant.snapshot();
        ASSERT_EQ(4u, state.orders.size());
        EXPECT_EQ(OrderStatus::Shipped, state.orders.back().status);
        EXPECT_EQ(400, state.warehouse.availableMaterial(21));
        EXPECT_EQ(10, state.currentTime);
    }

    TEST_F(ConsoleUiTest, OrderAndResourceViewsAreIndependentAndReadOnly)
    {
        plant.planOrder(1);
        const auto before = plant.statusReport();
        const auto order = run("5\n1\n2\n0\n");
        EXPECT_NE(std::string::npos, order.find("Заказ №2"));
        EXPECT_EQ(std::string::npos, order.find("Заказ №1"));
        const auto waiting = run("5\n2\n1\n0\n");
        EXPECT_NE(std::string::npos, waiting.find("Заказ №3"));
        EXPECT_EQ(std::string::npos, waiting.find("Заказ №2"));
        const auto stock = run("5\n3\n0\n");
        EXPECT_NE(std::string::npos, stock.find("Резерв"));
        EXPECT_EQ(std::string::npos, stock.find("Заказ №1"));
        EXPECT_EQ(std::string::npos, stock.find("несохранённые"));
        EXPECT_NE(std::string::npos, run("5\n1\n999\n0\n").find("Заказ №999 не найден"));
        EXPECT_EQ(before, plant.statusReport());
    }

    TEST_F(ConsoleUiTest, GuardNewEnterpriseBeforeLoadResetAndExit)
    {
        plant = Enterprise{};
        const auto text = run("3\n" + setupFields + "1\n3\n2\n" + data.u8string() + "\n0\n0\n" +
                              setup + "1\n0\n0\n0\n0\n1\n0\n1\n");
        EXPECT_NE(std::string::npos, text.find("Есть несохранённые изменения"));
        EXPECT_NE(std::string::npos, text.find("Команда отменена"));
        EXPECT_EQ(plant.snapshot().employees.at(0).fio(), "Анна Петрова");
        EXPECT_TRUE(plant.snapshot().orders.empty());
        EXPECT_EQ(1u, plant.snapshot().products.size());
    }

    TEST_F(ConsoleUiTest, FailedSaveDoesNotClearWarningOrExit)
    {
        const auto text = run("4\n2\nМедь\nг\n35\n0\n0\n2\nmissing-directory/test.json\n0\n0\n4\n1\n0\n0\n1\n");
        EXPECT_NE(std::string::npos, text.find("Ошибка"));
        EXPECT_NE(text.find("несохранённые"), text.rfind("несохранённые"));
        EXPECT_EQ(35, plant.snapshot().warehouse.availableMaterial(21));
    }

    TEST_F(ConsoleUiTest, NewMasterUnblocksPlanAndCancelledProductLeavesCatalogUntouched)
    {
        plant.reportEmployeeAbsence(8);
        ASSERT_FALSE(plant.snapshot().blocked.empty());
        const auto text = run("4\n4\nАлексей\n3\n5\nВал\n100\n0\n1\n/\n0\n0\n1\n");
        EXPECT_NE(std::string::npos, text.find("Команда отменена"));
        const auto state = plant.snapshot();
        EXPECT_TRUE(state.blocked.empty());
        EXPECT_EQ(2u, state.products.size());
        EXPECT_EQ(9u, state.orders.at(0).operations.at(1).employee);
    }

    TEST_F(ConsoleUiTest, TrainingStartsWithOneSelection)
    {
        Enterprise empty;
        std::istringstream input("1\n1\n3\n1\n0\n");
        std::ostringstream output;
        ConsoleUi(empty, input, output).run({}, data.u8string());
        EXPECT_NE(std::string::npos, output.str().find("Начать учебную смену"));
        EXPECT_EQ(OrderStatus::Planned, empty.snapshot().orders.at(0).status);
    }

    TEST_F(ConsoleUiTest, ReportShowsCurrentOperationShortageAndRussianLabels)
    {
        run("1\n3\n1\n4\n40\n0\n");
        const auto text = run("1\n1\n0\n");
        EXPECT_NE(std::string::npos, text.find("Втулка №101 × 50 шт.  |  В производстве"));
        EXPECT_NE(std::string::npos, text.find("> [0, 100)"));
        EXPECT_NE(std::string::npos, text.find("Точение №11"));
        EXPECT_NE(std::string::npos, text.find("не хватает сырья"));
        EXPECT_NE(std::string::npos, text.find("Готовая продукция"));
        EXPECT_EQ(std::string::npos, text.find("InProduction"));
    }

    TEST_F(ConsoleUiTest, FromCreationToShipmentAndJournal)
    {
        const auto text = run("1\n2\n101\n2\n4\n6\n3\n4\n4\n6\n8\n4\n0\n9\n4\n0\n3\n1\n0\n1\n1\n0\n");
        EXPECT_EQ(std::string::npos, text.find("Ошибка"));
        EXPECT_NE(std::string::npos, text.find("Создан заказ №4"));
        EXPECT_NE(std::string::npos, text.find("Принято 2, списано 0"));
        EXPECT_NE(std::string::npos, text.find("Заказ №4 отгружен"));
        EXPECT_NE(std::string::npos, text.find("Статус  |  заказ №4\n      На складе → Отгружен"));
        const auto state = plant.snapshot();
        ASSERT_EQ(4u, state.orders.size());
        EXPECT_EQ(OrderStatus::Shipped, state.orders[3].status);
        EXPECT_EQ(6, state.orders[3].deadline);
        EXPECT_EQ(0, state.warehouse.productStock(101));
    }

    TEST_F(ConsoleUiTest, ExcessMaterialDemandDoesNotBreakNextCommand)
    {
        const auto text = run("1\n2\n101\n100000000000000000\n2\n\n2\n101\n2\n4\n\n3\n4\n0\n0\n1\n");
        EXPECT_NE(text.find("Слишком большая потребность в сырье"), std::string::npos);
        const auto state = plant.snapshot();
        ASSERT_EQ(4u, state.orders.size());
        EXPECT_EQ(2, state.orders.back().quantity);
        EXPECT_EQ(OrderStatus::Planned, state.orders.back().status);
    }

    TEST_F(ConsoleUiTest, ImpossibleDeadlineCanBeCorrectedWithoutReenteringOrder)
    {
        const auto text = run("1\n2\n101\n100\n3\n100\n300\n0\n0\n1\n");
        EXPECT_NE(text.find("Минимум на партию: 300 мин"), std::string::npos);
        EXPECT_NE(text.find("Минимальная просрочка: 200 мин"), std::string::npos);
        const auto state = plant.snapshot();
        ASSERT_EQ(state.orders.size(), 4u);
        EXPECT_EQ(state.orders.back().deadline, 300);
        EXPECT_EQ(plant.events().size(), 1u);
    }

    TEST_F(ConsoleUiTest, DeadlineIsAbsoluteAndCanBeExplicitlyKept)
    {
        plant.advance(40);
        const auto text = run("1\n2\n101\n100\n3\n300\n!\n0\n0\n1\n");
        EXPECT_NE(text.find("готова на минуте 340"), std::string::npos);
        EXPECT_NE(text.find("Минимальная просрочка: 40 мин"), std::string::npos);
        EXPECT_EQ(plant.snapshot().orders.at(3).deadline, 300);
    }

    TEST_F(ConsoleUiTest, ExactOrEmptyDeadlineDoesNotWarn)
    {
        const auto text = run("1\n2\n101\n100\n2\n300\n2\n101\n100\n2\n\n0\n0\n1\n");
        EXPECT_EQ(text.find("Предупреждение"), std::string::npos);
        const auto state = plant.snapshot();
        EXPECT_EQ(state.orders.at(3).deadline, 300);
        EXPECT_FALSE(state.orders.at(4).deadline);
    }

    TEST_F(ConsoleUiTest, WarningAllowsCancellationOrRemovingDeadline)
    {
        run("1\n2\n101\n100\n3\n100\n/\n0\n0\n");
        EXPECT_EQ(plant.snapshot().orders.size(), 3u);
        EXPECT_TRUE(plant.events().empty());
        run("1\n2\n101\n100\n3\n100\n\n0\n0\n1\n");
        EXPECT_FALSE(plant.snapshot().orders.at(3).deadline);
    }

    TEST_F(ConsoleUiTest, MalformedNumbersAndUnknownIdsReturnToCommandPrompt)
    {
        const auto text = run("\nabc\n1\n33\n3\n-1\n3\n4294967296\n4\n2.5\n4\n12x\n"
                              "4\n9223372036854775808\n2\n101\n1\n5\n3\n999\n"
                              "4\n-5\n9\n1\n  2  \n101\n1\n2\n\n0\n0\n1\n4\n120\n");
        EXPECT_NE(std::string::npos, text.find("Обязательное поле пустое"));
        EXPECT_NE(std::string::npos, text.find("Неизвестная команда"));
        EXPECT_NE(std::string::npos, text.find("Заказ №999 не найден"));
        EXPECT_NE(std::string::npos, text.find("Выберите приоритет"));
        const auto state = plant.snapshot();
        ASSERT_EQ(4u, state.orders.size());
        EXPECT_EQ(Priority::Normal, state.orders.back().priority);
        EXPECT_FALSE(state.orders.back().deadline);
        EXPECT_EQ(0, plant.currentTime());
        EXPECT_EQ(1u, plant.events().size());
    }

    TEST_F(ConsoleUiTest, CancelOrEndOfInputDoesNotSubmitPartialCommand)
    {
        const auto text = run("3\n1\n0\n1\n2\n101\n/\n7\n1\n0\n?\n2\n101\n2\n3\n");
        EXPECT_NE(std::string::npos, text.find("Событий нет"));
        EXPECT_NE(std::string::npos, text.find("Команда отменена"));
        EXPECT_NE(text.find("1. Отчёт и план"), text.rfind("1. Отчёт и план"));
        EXPECT_TRUE(plant.events().empty());
        EXPECT_EQ(3u, plant.snapshot().orders.size());
    }

    TEST_F(ConsoleUiTest, ChangePriorityPostponeCancelAndReplenish)
    {
        const auto text = run("1\n3\n1\n5\n2\n4\n6\n1\n60\n7\n3\n1\n0\n2\n7\n10\n300\n0\n1\n1\n0\n");
        EXPECT_EQ(std::string::npos, text.find("Ошибка"));
        EXPECT_NE(std::string::npos, text.find("не хватает"));
        const auto state = plant.snapshot();
        EXPECT_EQ(Priority::Urgent, state.orders[1].priority);
        EXPECT_EQ(60, state.orders[0].slot.value().start);
        EXPECT_EQ(OrderStatus::Cancelled, state.orders[2].status);
        EXPECT_EQ(300, state.warehouse.availableMaterial(10));
    }

    TEST_F(ConsoleUiTest, FailureRepairAndCombinedJournalFilter)
    {
        run("1\n3\n1\n4\n40\n0\n2\n1\n3\n0\n1\n4\n60\n0\n2\n2\n3\n0\n");
        EXPECT_EQ(170, plant.snapshot().orders[0].slot.value().finish);
        const auto text = run("3\n4\n1\n3\n40\n40\n3\n0\n");
        EXPECT_NE(std::string::npos, text.find("Поломка  |  заказ №1  |  станок №3"));
        EXPECT_EQ(std::string::npos, text.find("  Минута 60\n"));
        EXPECT_EQ(std::string::npos, text.find("  Минута 0\n"));
        EXPECT_NE(std::string::npos, run("3\n4\n\n\n\n\n11\n0\n").find("Неизвестный тип"));
    }

    TEST_F(ConsoleUiTest, ManualAndTimedRestoration)
    {
        const auto text = run("2\n3\n3\n\n4\n3\n5\n8\n\n6\n8\n5\n8\n120\n0\n1\n4\n120\n0\n");
        EXPECT_EQ(std::string::npos, text.find("Ошибка"));
        EXPECT_NE(std::string::npos, text.find("[120, 170)"));
        EXPECT_TRUE(plant.snapshot().downtime.employeesUntil.empty());
        EXPECT_EQ(120, plant.currentTime());
    }

    TEST_F(ConsoleUiTest, RejectedBatchCannotBeShipped)
    {
        const auto text = run("1\n3\n1\n4\n150\n8\n1\n2\n9\n1\n1\n0\n");
        EXPECT_NE(std::string::npos, text.find("Партия отклонена"));
        EXPECT_NE(std::string::npos, text.find("Отгрузка возможна только со склада"));
        EXPECT_EQ(OrderStatus::Cancelled, plant.snapshot().orders[0].status);
    }

    TEST_F(ConsoleUiTest, MissingStartupFileCanBeCorrectedWithoutRestart)
    {
        plant = Enterprise{};
        const auto text = run("2\n" + data.u8string() + "\n1\n3\n1\n0\n", "missing-dir/no-such.json");
        EXPECT_NE(std::string::npos, text.find("Ошибка загрузки"));
        EXPECT_NE(std::string::npos, text.find("Загружено"));
        EXPECT_EQ(OrderStatus::Planned, plant.snapshot().orders.at(0).status);
    }

    TEST_F(ConsoleUiTest, SaveAndLoadWithSpacesAndUnicodeAndDeclineOverwrite)
    {
        fs::path dir;
        for (int i = 0; i < 1000; ++i)
        {
            const auto path = fs::temp_directory_path() / ("pe_ui_" + std::to_string(i));
            if (fs::create_directory(path)) { dir = path; break; }
        }
        ASSERT_FALSE(dir.empty());
        const auto file = dir / fs::u8path("Смена 1.json");
        const auto name = file.u8string() + "\n";
        const auto text = run("1\n3\n1\n4\n40\n0\n3\n3\n" + name + "0\n1\n4\n60\n0\n3\n3\n" + name + "0\n"
                              "2\n" + name + "0\n0\n");
        EXPECT_NE(std::string::npos, text.find("Сохранено"));
        EXPECT_EQ(60, plant.currentTime());
        const auto restored = run("3\n2\n" + name + "1\n0\n");
        EXPECT_NE(std::string::npos, restored.find("Загружено"));
        EXPECT_EQ(40, plant.currentTime());
        EXPECT_FALSE(plant.events().empty());
        EXPECT_EQ(plant.events().size(), JsonRepository(file).load().journal.entries().size());
        const auto saved = run("4\n2\nОлово\nг\n25\n0\n0\n2\n" + name + "1\n");
        EXPECT_NE(std::string::npos, saved.find("Сохранено в"));
        EXPECT_EQ(25, JsonRepository(file).load().warehouse.availableMaterial(21));
        fs::remove(file);
        fs::remove(dir);
    }
}
