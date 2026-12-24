#include "ConsoleUi.h"
#include "core/Enterprise.h"
#include "core/Exceptions.h"
#include "core/JsonRepository.h"

#include <algorithm>
#include <array>
#include <map>
#include <limits>
#include <utility>
#include <charconv>
#include <filesystem>
#include <istream>
#include <optional>
#include <ostream>
#include <vector>

namespace pe
{
    namespace
    {
        struct Section
        {
            const char* title;
            int firstCommand;
            std::vector<const char*> actions;
        };

        const std::array<Section, 5> sections{{
            {"Производство", 1, {"Отчёт и план", "Создать заказ", "Планировать",
                "Продвинуть время", "Сменить приоритет", "Перенести заказ",
                "Отменить заказ", "Контроль качества", "Отгрузить"}},
            {"Ресурсы", 10, {"Поломка", "Ремонт", "Простой станка", "Вернуть станок",
                "Отсутствие сотрудника", "Вернуть сотрудника", "Пополнить сырьё"}},
            {"Данные", 17, {"Журнал", "Открыть смену", "Сохранить смену", "Фильтр журнала",
                "Новое предприятие"}},
            {"Предприятие", 22, {"Справочники", "Новый материал", "Новый станок",
                "Новый сотрудник", "Новое изделие"}},
            {"Просмотр", 27, {"Найти заказ", "Фильтр заказов", "Склад и ресурсы", "Статистика"}}
        }};

        void showMenu(std::ostream& out, const Section* section)
        {
            out << "\n  " << (section ? section->title : "Главное меню") << "\n"
                << "  ------------------------------\n";
            if (section)
            {
                for (std::size_t i = 0; i < section->actions.size(); ++i)
                    out << "  " << i + 1 << ". " << section->actions[i] << '\n';
                out << "\n  0. Назад в главное меню\n";
            }
            else
            {
                for (std::size_t i = 0; i < sections.size(); ++i)
                    out << "  " << i + 1 << ". " << sections[i].title << '\n';
                out << "\n  ?  Краткая инструкция     0. Выход\n";
            }
        }

        constexpr std::array<const char*, 10> eventNames{
            "Создание", "Статус", "Поломка", "Дефицит", "Брак",
            "Перенос", "Приоритет", "Простой", "Восстановление", "Контроль качества"
        };

        constexpr auto help = R"(
  ПАМЯТКА ДИСПЕТЧЕРА
  Числа в каждой строке вводите из главного меню, по одному с Enter.
  5 → 3   Склад. Для новых заказов смотрите колонку «Свободно».
  2 → 7   Пополнить сырьё. Введите номер материала и количество.
  4 → 1   Справочники. Здесь указаны нормы расхода и операции.
  1 → 2   Создать заказ. Выберите изделие, количество, приоритет и срок.
  1 → 3   Рассчитать план. Введите номер заказа и запомните конец партии.
  1 → 4   Перейти к минуте окончания. Укажите время от начала смены.
  1 → 8   Контроль. Введите номер заказа и число дефектных изделий.
  1 → 9   Отгрузить принятую партию по номеру заказа.
  3 → 3   Сохранить смену вместе с журналом. История событий: 3 → 1.

  0 возвращает из раздела в главное меню. / отменяет ввод.
  Подробный пример с числами — в файле guide.html рядом с программой.
)";

        const std::map<std::string, std::string> examples{
            {"start.json", "Начало смены без заказов"},
            {"queue.json", "Очередь заказов"},
            {"plan.json", "Готовый план"},
            {"shift.json", "Смена в работе"},
            {"quality.json", "Контроль качества"},
            {"failure.json", "Поломка станка"},
            {"acceptance.json", "Нехватка сырья"}
        };

        std::filesystem::path dataFolder(const std::string& example)
        {
            const auto folder = std::filesystem::u8path(example).parent_path();
            return folder.empty() ? std::filesystem::current_path() : folder;
        }

        struct EndOfInput {};
        struct CancelInput {};

        template<class T>
        T number(const std::string& value)
        {
            if (value.empty())
                throw InvalidArgumentError("Обязательное поле пустое");
            T result{};
            const auto end = value.data() + value.size();
            const auto parsed = std::from_chars(value.data(), end, result);
            if (parsed.ec != std::errc{} || parsed.ptr != end)
                throw InvalidArgumentError("Введите целое число в допустимом диапазоне");
            return result;
        }

        template<class T>
        std::optional<T> optionalNumber(const std::string& value)
        {
            if (value.empty()) return std::nullopt;
            return number<T>(value);
        }

        std::filesystem::path jsonPath(const std::string& file)
        {
            if (file.empty()) throw InvalidArgumentError("Укажите путь к файлу");
            return std::filesystem::u8path(file);
        }
    }

    ConsoleUi::ConsoleUi(Enterprise& enterprise, std::istream& input, std::ostream& output)
        : enterprise_(enterprise), in_(input), out_(output) {}

    std::string ConsoleUi::line(const char* prompt)
    {
        out_ << prompt << " > " << std::flush;
        std::string text;
        if (!std::getline(in_, text)) throw EndOfInput{};
        const auto first = text.find_first_not_of(" \t\r");
        if (first == std::string::npos) return {};
        text = text.substr(first, text.find_last_not_of(" \t\r") - first + 1);
        if (text == "/") throw CancelInput{};
        return text;
    }

    bool ConsoleUi::confirm(const char* prompt)
    {
        const auto answer = line(prompt);
        if (answer.empty() || answer == "0") return false;
        if (answer == "1") return true;
        throw InvalidArgumentError("Подтвердите действие (цифра 1) или отмените (цифра 0)");
    }

    Priority ConsoleUi::priority()
    {
        switch (number<int>(line("Приоритет (1 низкий, 2 обычный, 3 высокий, 4 срочный)")))
        {
        case 1: return Priority::Low;
        case 2: return Priority::Normal;
        case 3: return Priority::High;
        case 4: return Priority::Urgent;
        default: throw InvalidArgumentError("Выберите приоритет (от 1 до 4)");
        }
    }

    bool ConsoleUi::startSession()
    {
        while (true)
        {
            out_ << "\n  НАЧАЛО РАБОТЫ\n"
                 << "  1. Начать учебную смену   — каталог изделий, сырьё и сотрудники\n"
                 << "  2. Открыть смену          — сохранения и примеры\n"
                 << "  3. Создать предприятие    — заполнить справочники с нуля\n"
                 << "\n  ?  Краткая инструкция     0. Выход\n";
            try
            {
                const auto input = line("Выберите действие");
                if (input == "0") return false;
                if (input == "?") { out_ << help; continue; }
                if (input == "1")
                {
                    if (exampleFile_.empty() || !std::filesystem::is_regular_file(jsonPath(exampleFile_)))
                        throw StorageError("Нет учебного файла. Откройте смену или создайте предприятие.");
                    load(exampleFile_);
                }
                else if (input == "2") load(chooseFile());
                else if (input == "3")
                {
                    editCatalog(21);
                    dirty_ = true;
                }
                else throw InvalidArgumentError("Выберите 1, 2, 3 или 0 для выхода.");
                return true;
            }
            catch (const EndOfInput&) { return false; }
            catch (const CancelInput&) { out_ << "Ввод отменён.\n"; }
            catch (const EnterpriseError& error) { out_ << "Ошибка. " << error.what() << '\n'; }
            catch (const std::filesystem::filesystem_error& error)
            {
                out_ << "Ошибка доступа к файлу. " << error.what() << '\n';
            }
        }
    }

    std::string ConsoleUi::chooseFile()
    {
        namespace fs = std::filesystem;
        const auto folder = dataFolder(exampleFile_);
        std::vector<fs::path> saved, samples;
        for (const auto& entry : fs::directory_iterator(folder))
        {
            const auto& path = entry.path();
            if (!entry.is_regular_file() || path.extension() != ".json") continue;
            (examples.count(path.filename().u8string()) ? samples : saved).push_back(path);
        }
        std::sort(saved.begin(), saved.end());
        std::sort(samples.begin(), samples.end());
        out_ << "\n  СОХРАНЁННЫЕ СМЕНЫ\n";
        if (saved.empty()) out_ << "  Сохранений рядом с программой пока нет.\n";
        std::size_t n = 0;
        for (const auto& path : saved)
            out_ << "  " << ++n << ". " << path.filename().u8string() << '\n';
        if (!samples.empty()) out_ << "\n  УЧЕБНЫЕ ПРИМЕРЫ\n";
        for (const auto& path : samples)
        {
            const auto name = path.filename().u8string();
            out_ << "  " << ++n << ". " << examples.at(name) << "  (" << name << ")\n";
        }
        const auto input = line("Номер из списка или путь к файлу (0 назад)");
        if (input == "0") throw CancelInput{};
        if (!input.empty() && input.find_first_not_of("0123456789") == std::string::npos)
        {
            const auto index = number<std::size_t>(input);
            if (index == 0 || index > n) throw InvalidArgumentError("Такого номера в списке нет.");
            return (index <= saved.size() ? saved[index - 1] : samples[index - saved.size() - 1]).u8string();
        }
        return (folder / jsonPath(input)).u8string();
    }

    void ConsoleUi::load(const std::string& file)
    {
        const auto path = jsonPath(file);
        Enterprise next;
        next.load(JsonRepository(path));
        const auto state = next.snapshot();
        if (state.products.empty())
            throw StorageError("В файле нет изделий. Выберите другую смену или создайте предприятие.");
        enterprise_ = std::move(next);
        dirty_ = false;
        out_ << "\n  Загружено из " << path.filename().u8string() << "  |  Минута " << state.currentTime
             << "\n  Изделий: " << state.products.size() << "   Заказов: " << state.orders.size()
             << "   Станков: " << state.equipment.size() << "   Сотрудников: " << state.employees.size()
             << "   Событий: " << state.journal.entries().size() << '\n';
    }

    void ConsoleUi::save()
    {
        namespace fs = std::filesystem;
        const auto folder = dataFolder(exampleFile_);
        const auto name = line("Имя смены или путь (Enter — Смена.json)");
        auto path = folder / jsonPath(name.empty() ? "Смена.json" : name);
        if (path.extension() != ".json") path += ".json";
        if (fs::exists(path))
        {
            for (const auto& item : examples)
            {
                const auto sample = folder / item.first;
                if (fs::exists(sample) && fs::equivalent(path, sample))
                    throw InvalidArgumentError("Это учебный пример. Сохраните смену под другим именем.");
            }
            if (!confirm("Файл существует. Заменить? (1 да, 0 нет)")) throw CancelInput{};
        }
        enterprise_.save(JsonRepository(path));
        dirty_ = false;
        out_ << "Сохранено в " << path.u8string() << '\n';
    }

    void ConsoleUi::protectChanges()
    {
        if (!dirty_) return;
        out_ << "\n  Есть несохранённые изменения. Сохраните смену, чтобы не потерять новые события.\n";
        const auto choice = line("1 продолжить без сохранения, 2 сохранить, 0 отменить");
        if (choice == "2") save();
        else if (choice != "1") throw CancelInput{};
    }

    void ConsoleUi::editCatalog(int command)
    {
        const bool creating = command == 21;
        EnterpriseSetup draft;
        if (creating)
            out_ << "\n  НОВОЕ ПРЕДПРИЯТИЕ\n"
                 << "  Номера назначаются автоматически. / отменяет всю настройку.\n"
                 << "  До подтверждения текущее предприятие сохранится.\n";
        else
            out_ << "\n  ДОБАВЛЕНИЕ В СПРАВОЧНИК    |    / отменяет ввод\n";

        const auto name = [this](const char* prompt) {
            for (;;)
            {
                auto value = line(prompt);
                if (!value.empty()) return value;
                out_ << "Введите непустое название или имя.\n";
            }
        };
        const auto ask = [this](const char* prompt, Quantity low, Quantity high, bool defaultOne = false) {
            for (;;)
            {
                const auto input = line(prompt);
                if (defaultOne && input.empty()) return Quantity{1};
                try
                {
                    const auto value = number<Quantity>(input);
                    if (value >= low && value <= high) return value;
                    out_ << "Допустимый диапазон от " << low << " до " << high << ".\n";
                }
                catch (const InvalidArgumentError& error) { out_ << error.what() << '\n'; }
            }
        };
        const auto count = [&](const char* prompt) { return ask(prompt, 1, std::numeric_limits<Id>::max(), true); };
        const auto machine = [&] {
            return static_cast<EquipmentType>(ask("Тип станка (1 токарный, 2 фрезерный, 3 пресс)", 1, 3) - 1);
        };
        const auto level = [&](Qualification maxLevel) {
            return static_cast<Qualification>(ask("Квалификация (1 ученик, 2 рабочий, 3 мастер)",
                                                  1, static_cast<int>(maxLevel) + 1) - 1);
        };

        std::map<MaterialId, std::string> materials;
        std::vector<EquipmentType> types;
        Qualification highest = Qualification::Apprentice;
        if (creating || command == 23)
        {
            if (creating) out_ << "\n  1/4  СЫРЬЁ\n";
            const auto size = creating ? count("Сколько видов сырья? (Enter = 1)") : 1;
            for (Quantity i = 1; i <= size; ++i)
            {
                if (creating) out_ << "  Материал №" << i << '\n';
                draft.materials.push_back({name("Название"), name("Единица измерения (г, мл, шт.)"),
                                           ask("Остаток", 0, std::numeric_limits<Quantity>::max())});
                const auto& stock = draft.materials.back();
                materials.emplace(static_cast<Id>(i), stock.name + " (" + stock.unit + ")");
            }
        }
        if (creating || command == 24)
        {
            if (creating) out_ << "\n  2/4  ОБОРУДОВАНИЕ\n";
            const auto size = creating ? count("Сколько станков? (Enter = 1)") : 1;
            for (Quantity i = 1; i <= size; ++i)
            {
                if (creating) out_ << "  Станок №" << i << '\n';
                draft.equipment.push_back(machine());
            }
            types = draft.equipment;
        }
        if (creating || command == 25)
        {
            if (creating) out_ << "\n  3/4  СОТРУДНИКИ\n";
            const auto size = creating ? count("Сколько сотрудников? (Enter = 1)") : 1;
            for (Quantity i = 1; i <= size; ++i)
            {
                if (creating) out_ << "  Сотрудник №" << i << '\n';
                draft.employees.push_back({name("ФИО"), level(Qualification::Master)});
                highest = std::max(highest, draft.employees.back().qualification);
            }
        }
        if (command == 26)
        {
            const auto state = enterprise_.snapshot();
            for (const auto& [id, stock] : state.warehouse.materials())
                materials.emplace(id, stock.name() + " (" + stock.unit() + ")");
            for (const auto& equipment : state.equipment) types.push_back(equipment.type());
            for (const auto& worker : state.employees) highest = std::max(highest, worker.qualification());
            if (materials.empty() || types.empty() || state.employees.empty())
                throw InvalidArgumentError("Сначала добавьте сырьё, станок и сотрудника командами 23–25");
        }

        if (creating) out_ << "\n  4/4  ИЗДЕЛИЯ И МАРШРУТЫ\n";
        const auto items = creating ? count("Сколько видов изделий? (Enter = 1)") : (command == 26 ? 1 : 0);
        for (Quantity i = 1; i <= items; ++i)
        {
            if (creating) out_ << "  Изделие №" << i << '\n';
            EnterpriseSetup::Item item;
            item.name = name("Название изделия");
            do
            {
                out_ << "  Расход на одно изделие. Для ненужного материала введите 0.\n";
                for (const auto& [id, description] : materials)
                {
                    out_ << "  №" << id << "  " << description << "  ";
                    const auto amount = ask("Расход", 0, std::numeric_limits<Quantity>::max());
                    if (amount) item.materials.emplace(id, amount);
                }
                if (item.materials.empty()) out_ << "Укажите хотя бы один материал с положительным расходом.\n";
            } while (item.materials.empty());

            const auto steps = count("Сколько операций в маршруте? (Enter = 1)");
            for (Quantity j = 1; j <= steps; ++j)
            {
                out_ << "  Операция " << j << " из " << steps << '\n';
                const auto title = name("Название операции");
                const auto minutes = ask("Минут на одно изделие", 1, std::numeric_limits<SimTime>::max());
                auto type = machine();
                while (std::find(types.begin(), types.end(), type) == types.end())
                {
                    out_ << "Такого станка нет. Выберите тип из справочника.\n";
                    type = machine();
                }
                out_ << "  Требования к сотруднику. Максимальный доступный уровень "
                     << static_cast<int>(highest) + 1 << ".\n";
                item.route.push_back({title, minutes, type, level(highest)});
            }
            draft.products.push_back(std::move(item));
        }

        if (!creating)
        {
            enterprise_.extend(draft);
            out_ << "Запись добавлена. Номер указан в справочнике.\n" << enterprise_.catalogReport();
            return;
        }
        out_ << "\n  Материалов " << draft.materials.size() << "  |  Станков " << draft.equipment.size()
             << "  |  Сотрудников " << draft.employees.size() << "  |  Изделий " << items << '\n';
        if (!confirm("Начать с минуты 0 и заменить текущее состояние и журнал? (1 да, 0 нет)"))
            throw CancelInput{};
        protectChanges();
        enterprise_.create(draft);
        out_ << "Предприятие создано. Создать заказ можно в разделе «Производство», сохранить — в разделе «Данные».\n";
    }

    void ConsoleUi::journal(bool filtered)
    {
        EventFilter filter;
        if (filtered)
        {
            out_ << "Enter пропускает условие. Границы времени включены.\n";
            filter.order = optionalNumber<OrderId>(line("Номер заказа"));
            filter.equipment = optionalNumber<EquipmentId>(line("Номер станка"));
            filter.from = optionalNumber<SimTime>(line("С минуты"));
            filter.until = optionalNumber<SimTime>(line("По минуту"));
            for (std::size_t i = 0; i < eventNames.size(); ++i)
                out_ << i + 1 << " " << eventNames[i] << (i % 3 == 2 ? "\n" : "   ");
            out_ << '\n';
            if (const auto type = optionalNumber<unsigned>(line("Тип события")))
            {
                if (*type == 0 || *type > eventNames.size())
                    throw InvalidArgumentError("Неизвестный тип события");
                filter.type = static_cast<EventType>(*type - 1);
            }
        }
        const auto events = enterprise_.events(filter);
        out_ << "\n  " << (filtered ? "ЖУРНАЛ ПО ФИЛЬТРУ" : "ЖУРНАЛ СОБЫТИЙ")
             << "    |    Записей " << events.size() << '\n';
        if (events.empty()) out_ << "  Событий нет.\n";
        std::optional<SimTime> minute;
        for (const auto& event : events)
        {
            if (minute != event.time)
            {
                minute = event.time;
                out_ << "\n  Минута " << *minute << '\n' << "  " << std::string(40, '-') << '\n';
            }
            out_ << "    " << eventNames.at(static_cast<std::size_t>(event.type));
            if (event.order) out_ << "  |  заказ №" << *event.order;
            if (event.equipment) out_ << "  |  станок №" << *event.equipment;
            out_ << "\n      " << event.description << '\n';
        }
    }

    void ConsoleUi::execute(int command)
    {
        const auto order = [this] { return number<OrderId>(line("Номер заказа")); };
        const auto machine = [this] { return number<EquipmentId>(line("Номер станка")); };
        const auto worker = [this] { return number<EmployeeId>(line("Номер сотрудника")); };
        const auto until = [this] {
            return optionalNumber<SimTime>(line("Минута возврата (Enter для ручного возврата)"));
        };

        switch (command)
        {
        case 1:
            out_ << enterprise_.statusReport() << '\n';
            return;
        case 2:
        {
            const auto& products = enterprise_.snapshot().products;
            if (products.empty())
                throw InvalidArgumentError("Каталог изделий пуст. В главном меню выберите 3 (Данные), "
                                           "затем 2 (Открыть смену) или 5 (Новое предприятие).");

            out_ << "Доступные изделия:\n";
            for (const auto& item : products)
                out_ << "  №" << item.id() << "  " << item.name() << '\n';

            ProductId product{};
            auto selected = products.end();
            for (;;)
            {
                const auto input = line("Номер изделия (/ отмена)");
                try
                {
                    product = number<ProductId>(input);
                }
                catch (const InvalidArgumentError& error)
                {
                    out_ << error.what() << '\n';
                    continue;
                }
                selected = std::find_if(products.begin(), products.end(),
                                        [product](const auto& item) { return item.id() == product; });
                if (selected != products.end()) break;
                out_ << "Вид продукции №" << product << " не найден. Выберите номер из списка.\n";
            }
            const auto quantity = number<Quantity>(line("Количество изделий"));
            const auto now = enterprise_.currentTime();
            const auto earliest = selected->earliestFinish(quantity, now);
            out_ << "Минимум на партию: " << earliest - now << " мин. Сейчас минута " << now
                 << ".\nБез очереди и простоев заказ будет готов на минуте " << earliest << ".\n";
            const auto level = priority();
            std::optional<SimTime> deadline;
            for (;;)
            {
                const auto input = line(deadline
                    ? "Новый срок (Enter без срока, ! оставить прежний, / отмена)"
                    : "Срок готовности в минутах от начала смены (Enter без срока)");
                if (deadline && input == "!") break;
                try
                {
                    const auto value = optionalNumber<SimTime>(input);
                    if (value && *value < 0)
                        throw InvalidArgumentError("Срок не может быть отрицательным");
                    deadline = value;
                }
                catch (const InvalidArgumentError& error)
                {
                    out_ << error.what() << '\n';
                    continue;
                }
                if (!deadline || *deadline >= earliest) break;
                out_ << "Предупреждение: к минуте " << *deadline << " изготовить партию невозможно.\n"
                     << "Даже без ожидания она будет готова на минуте " << earliest
                     << ". Минимальная просрочка: " << earliest - *deadline << " мин.\n";
            }
            const auto id = enterprise_.createOrder(product, quantity, level, deadline);
            out_ << "Создан заказ №" << id << ". Для расчёта плана выберите 3.\n";
            return;
        }
        case 3:
            enterprise_.planOrder(order());
            out_ << "Очередь пересчитана.\n" << enterprise_.statusReport() << '\n';
            return;
        case 4:
            enterprise_.advance(number<SimTime>(line("До какой минуты продвинуть время")));
            out_ << enterprise_.statusReport() << '\n';
            return;
        case 5:
        {
            const auto id = order();
            enterprise_.changePriority(id, priority());
            break;
        }
        case 6:
        {
            const auto id = order();
            enterprise_.postponeOrder(id, number<SimTime>(line("Новая минута старта")));
            break;
        }
        case 7:
        {
            const auto id = order();
            if (!confirm("Отменить заказ? (1 да, 0 нет)")) throw CancelInput{};
            enterprise_.cancelOrder(id);
            break;
        }
        case 8:
        {
            const auto id = order();
            const auto result = enterprise_.checkQuality(id, number<Quantity>(line("Количество дефектных изделий")));
            out_ << (result.rejected() ? "Партия отклонена" : "Партия принята")
                 << ". Принято " << result.accepted << ", списано " << result.scrapped << ".\n";
            return;
        }
        case 9:
        {
            const auto id = order();
            enterprise_.shipOrder(id);
            out_ << "Заказ №" << id << " отгружен.\n";
            return;
        }
        case 10: enterprise_.reportEquipmentFailure(machine()); break;
        case 11: enterprise_.repairEquipment(machine()); break;
        case 12:
        {
            const auto id = machine();
            enterprise_.pauseEquipment(id, until());
            break;
        }
        case 13: enterprise_.resumeEquipment(machine()); break;
        case 14:
        {
            const auto id = worker();
            enterprise_.reportEmployeeAbsence(id, until());
            break;
        }
        case 15: enterprise_.returnEmployee(worker()); break;
        case 16:
        {
            const auto id = number<MaterialId>(line("Номер материала"));
            enterprise_.restockMaterial(id, number<Quantity>(line("Количество в единицах склада")));
            break;
        }
        case 17: journal(false); return;
        case 18:
        {
            const auto file = chooseFile();
            if (dirty_) protectChanges();
            else if (!enterprise_.events().empty() &&
                !confirm("Открыть другую смену с её журналом? (1 да, 0 нет)"))
                throw CancelInput{};
            load(file);
            return;
        }
        case 19: save(); return;
        case 20: journal(true); return;
        case 21: case 23: case 24: case 25: case 26: editCatalog(command); return;
        case 22: out_ << enterprise_.catalogReport(); return;
        case 27: out_ << enterprise_.ordersReport(order()); return;
        case 28:
        {
            out_ << "  1 Новый   2 Запланирован   3 В производстве   4 На контроле\n"
                 << "  5 На складе   6 Отгружен   7 Отменён\n";
            const auto value = number<int>(line("Статус заказа"));
            if (value < 1 || value > 7) throw InvalidArgumentError("Выберите статус от 1 до 7");
            out_ << enterprise_.ordersReport({}, static_cast<OrderStatus>(value - 1));
            return;
        }
        case 29: out_ << enterprise_.resourcesReport() << '\n'; return;
        case 30: out_ << enterprise_.statisticsReport(); return;
        default: throw InvalidArgumentError("Неизвестная команда. Введите ? для просмотра меню");
        }
        out_ << "План обновлён.\n" << enterprise_.statusReport() << '\n';
    }

    void ConsoleUi::run(const std::string& initialFile, const std::string& exampleFile)
    {
        exampleFile_ = exampleFile;
        out_ << "\n  ПРОИЗВОДСТВЕННОЕ ПРЕДПРИЯТИЕ\n";
        if (!initialFile.empty())
        {
            try { load(initialFile); }
            catch (const EnterpriseError& error) { out_ << "Ошибка загрузки. " << error.what() << '\n'; }
        }
        if (enterprise_.snapshot().products.empty() && !startSession()) return;
        const Section* section = nullptr;
        showMenu(out_, section);
        out_ << "\n  Проверить сырьё: 5 → 3. Создать заказ: 1 → 2. После каждой цифры нажмите Enter.\n";
        for (;;)
        {
            try
            {
                out_ << "\nМинута " << enterprise_.currentTime() << (dirty_ ? "  * не сохранено" : "") << "  |  ";
                if (section) out_ << section->title << "  |  ";
                const auto input = line(section ? "Команда (? меню, 0 назад)" : "Раздел (1–5, 0 выход)");
                if (input == "?")
                {
                    if (!section) out_ << help;
                    showMenu(out_, section);
                    continue;
                }
                const auto choice = number<int>(input);
                if (choice == 0)
                {
                    if (!section)
                    {
                        protectChanges();
                        return;
                    }
                    section = nullptr;
                    showMenu(out_, section);
                    continue;
                }
                if (!section)
                {
                    if (choice < 1 || choice > static_cast<int>(sections.size()))
                        throw InvalidArgumentError("Выберите раздел от 1 до 5");
                    section = &sections[choice - 1];
                    showMenu(out_, section);
                    out_ << "  / отменяет ввод команды. Время указывается в минутах от начала симуляции.\n";
                    continue;
                }
                if (choice < 1 || choice > static_cast<int>(section->actions.size()))
                    throw InvalidArgumentError("Неизвестная команда. Введите ? для просмотра меню");
                const int command = section->firstCommand + choice - 1;
                execute(command);
                if ((command >= 2 && command <= 16) || command == 21 ||
                    (command >= 23 && command <= 26))
                    dirty_ = true;
            }
            catch (const EndOfInput&) { return; }
            catch (const CancelInput&)
            {
                out_ << "Команда отменена.\n";
                showMenu(out_, section);
            }
            catch (const EnterpriseError& error)
            {
                out_ << "Ошибка. " << error.what() << '\n';
                showMenu(out_, section);
            }
            catch (const std::filesystem::filesystem_error& error)
            {
                out_ << "Ошибка доступа к файлу. " << error.what() << '\n';
            }
        }
    }
}
