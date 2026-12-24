#include "core/JsonRepository.h"
#include "core/Exceptions.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <fstream>
#include <initializer_list>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <utility>

namespace pe
{
    namespace
    {
        namespace fs = std::filesystem;
        using Json = nlohmann::json;
        constexpr int version = 4;

        // Имена в файле не зависят от языка интерфейса и порядка перечисления.
        const std::map<EventType, std::string> eventNames{
            {EventType::OrderCreated, "OrderCreated"},
            {EventType::StatusChanged, "StatusChanged"},
            {EventType::EquipmentFailure, "EquipmentFailure"},
            {EventType::MaterialShortage, "MaterialShortage"},
            {EventType::Defect, "Defect"},
            {EventType::Postponed, "Postponed"},
            {EventType::PriorityChanged, "PriorityChanged"},
            {EventType::Downtime, "Downtime"},
            {EventType::ResourceRestored, "ResourceRestored"},
            {EventType::QualityChecked, "QualityChecked"}
        };

        template<class T>
        T number(const Json& object, const char* key)
        {
            const auto& value = object.at(key);
            // get<T>() сам по себе допускает усечение и переполнение.
            if (!value.is_number_integer() ||
                (!value.is_number_unsigned() && value.get<std::int64_t>() < 0) ||
                value.get<std::uint64_t>() > std::uint64_t(std::numeric_limits<T>::max()))
                throw StorageError(std::string("Недопустимое число в поле ") + key);
            return value.get<T>();
        }

        template<class T>
        T readEnum(const Json& value, std::initializer_list<T> variants)
        {
            const auto& name = value.get_ref<const std::string&>();
            for (auto variant : variants)
                if (toString(variant) == name)
                    return variant;
            throw StorageError("Неизвестное значение перечисления: " + name);
        }

        template<class T>
        std::string_view enumName(T value)
        {
            const auto name = toString(value);
            if (name == "Unknown")
                throw StorageError("Недопустимое значение перечисления");
            return name;
        }

        ProductionSlot readSlot(const Json& slot)
        {
            return {number<SimTime>(slot, "start"), number<SimTime>(slot, "finish")};
        }

        Json writeSlot(ProductionSlot slot)
        {
            return {{"start", slot.start}, {"finish", slot.finish}};
        }

        EquipmentType equipmentType(const Json& value)
        {
            return readEnum(value, {EquipmentType::Lathe, EquipmentType::Mill, EquipmentType::Press});
        }

        Qualification qualification(const Json& value)
        {
            return readEnum(value, {Qualification::Apprentice, Qualification::Worker, Qualification::Master});
        }

        const Json::array_t& array(const Json& object, const char* key)
        {
            return object.at(key).get_ref<const Json::array_t&>();
        }

        template<class Collection>
        std::set<Id> uniqueIds(const Collection& objects)
        {
            std::set<Id> ids;
            for (const auto& object : objects)
                if (!ids.insert(object.id()).second)
                    throw StorageError("Повторяется идентификатор объекта");
            return ids;
        }

        // Для каждого ресурса сортируем интервалы [начало, конец) независимо
        // от порядка заказов в файле. Соседние операции могут иметь общую границу.
        using Calendar = std::map<Id, std::vector<std::pair<SimTime, SimTime>>>;

        void checkCalendar(Calendar& calendar, const char* resource)
        {
            for (auto& [id, slots] : calendar)
            {
                std::sort(slots.begin(), slots.end());
                for (std::size_t i = 1; i < slots.size(); ++i)
                    if (slots[i].first < slots[i - 1].second)
                        throw StorageError(std::string("Пересечение операций: ") + resource +
                                           " №" + std::to_string(id));
            }
        }

        void validate(const EnterpriseSnapshot& state)
        {
            if (state.currentTime < 0)
                throw StorageError("Отрицательное время предприятия");

            const auto products = uniqueIds(state.products);
            const auto equipment = uniqueIds(state.equipment);
            const auto employees = uniqueIds(state.employees);
            for (const auto& [id, end] : state.downtime.equipmentUntil)
                if (!equipment.count(id) || end <= state.currentTime)
                    throw StorageError("Неверный простой станка");
            for (const auto& [id, end] : state.downtime.employeesUntil)
                if (!employees.count(id) || end <= state.currentTime)
                    throw StorageError("Неверный простой сотрудника");
            for (const auto& machine : state.equipment)
                if (state.downtime.equipmentUntil.count(machine.id()) && machine.state() != EquipmentState::Busy)
                    throw StorageError("Простой задан для незанятого станка");
            for (const auto& worker : state.employees)
                if (state.downtime.employeesUntil.count(worker.id()) && worker.state() == EmployeeState::Free)
                    throw StorageError("Простой задан для свободного сотрудника");

            std::map<ProductId, std::set<OperationId>> routes;
            std::map<ProductId, const Product*> catalog;
            for (const auto& product : state.products)
            {
                catalog.emplace(product.id(), &product);
                for (const auto& step : product.route())
                    routes[product.id()].insert(step.id());
            }

            Calendar machines, workers;
            std::map<OrderId, MaterialAmounts> reservations;
            for (const auto& [id, material] : state.warehouse.materials())
                for (const auto& [order, amount] : material.reservations())
                    reservations[order].emplace(id, amount);

            std::set<OrderId> orders;
            for (const auto& order : state.orders)
            {
                if (!orders.insert(order.id).second)
                    throw StorageError("Повторяется номер заказа");
                Order::fromSnapshot(order);
                if (state.shortages.count(order.id) && order.status != OrderStatus::New)
                    throw StorageError("Дефицит у запущенного или запланированного заказа");
                if (const auto it = state.blocked.find(order.id); it != state.blocked.end())
                    if ((order.status != OrderStatus::New && order.status != OrderStatus::InProduction) ||
                        order.slot || !routes[order.product].count(it->second.operation))
                        throw StorageError("Остановка не соответствует заказу");
                // В старых снимках справочников нет.
                if (!products.empty() && !products.count(order.product))
                    throw StorageError("Неизвестное изделие в заказе");
                if (!catalog.empty() &&
                    (order.status == OrderStatus::New || order.status == OrderStatus::Planned))
                {
                    const auto& product = *catalog.at(order.product);
                    const auto start = order.slot ? order.slot->start
                                                  : std::max(state.currentTime, order.earliestStart);
                    product.earliestFinish(order.quantity, start);
                    const auto required = product.batchMaterials(order.quantity);
                    // Старые смены могут содержать предварительный резерв для New.
                    if (order.status == OrderStatus::Planned && reservations[order.id] != required)
                        throw StorageError("Резерв сырья не соответствует заказу №" + std::to_string(order.id));
                }
                if (order.lastProgressTime > state.currentTime)
                    throw StorageError("Время пересчёта позже времени предприятия");
                for (const auto& op : order.operations)
                {
                    if (!equipment.count(op.equipment) || !employees.count(op.employee))
                        throw StorageError("Неизвестный ресурс в операции");
                    if (!products.empty() && !routes[order.product].count(op.operation))
                        throw StorageError("Операция отсутствует в маршруте изделия");
                    machines[op.equipment].emplace_back(op.slot.start, op.slot.finish);
                    workers[op.employee].emplace_back(op.slot.start, op.slot.finish);
                }
            }
            checkCalendar(machines, "станок");
            checkCalendar(workers, "сотрудник");
            for (const auto& [id, amounts] : state.shortages)
            {
                if (!orders.count(id) || amounts.empty() || state.blocked.count(id))
                    throw StorageError("Некорректный дефицит заказа");
                for (const auto& [material, amount] : amounts)
                    if (amount <= 0 || !state.warehouse.materials().count(material))
                        throw StorageError("Некорректное количество недостающего сырья");
            }
            for (const auto& [id, reason] : state.blocked)
                if (!orders.count(id) || (!reason.noEquipment && !reason.noEmployee))
                    throw StorageError("Некорректная причина остановки");
            for (const auto& event : state.journal.entries())
            {
                if (event.time > state.currentTime || !eventNames.count(event.type) ||
                    (event.order && !orders.count(*event.order)) ||
                    (event.equipment && !equipment.count(*event.equipment)))
                    throw StorageError("Некорректное событие журнала смены");
            }
            for (const auto& reservation : reservations)
                if (!orders.count(reservation.first))
                    throw StorageError("Резерв для неизвестного заказа");
            for (const auto& stock : state.warehouse.products())
                if (!products.count(stock.first))
                    throw StorageError("Неизвестное изделие на складе");
            for (const auto& product : state.products)
                for (const auto& part : product.specification())
                    if (!state.warehouse.materials().count(part.first))
                        throw StorageError("Неизвестное сырьё в спецификации");
        }

        OrderSnapshot readOrder(const Json& item, int format)
        {
            OrderSnapshot order{};
            order.id = number<OrderId>(item, "id");
            order.product = number<ProductId>(item, "product");
            order.quantity = number<Quantity>(item, "quantity");
            order.priority = readEnum(item.at("priority"), {
                Priority::Low, Priority::Normal, Priority::High, Priority::Urgent});
            order.status = readEnum(item.at("status"), {
                OrderStatus::New, OrderStatus::Planned, OrderStatus::InProduction,
                OrderStatus::QualityCheck, OrderStatus::InStock, OrderStatus::Shipped,
                OrderStatus::Cancelled});
            order.earliestStart = number<SimTime>(item, "earliestStart");
            if (format >= 3)
            {
                const auto& quality = item.at("quality");
                if (!quality.is_null())
                    order.quality = QualityResult{number<Quantity>(quality, "defective"),
                        number<Quantity>(quality, "accepted"), number<Quantity>(quality, "scrapped")};
            }
            else if (order.status == OrderStatus::InStock || order.status == OrderStatus::Shipped)
            {
                // До версии 3 на склад принималась только целая партия.
                order.quality = QualityControl::inspect(order.quantity, 0);
            }
            if (!item.at("slot").is_null())
                order.slot = readSlot(item.at("slot"));
            if (format == 1)
            {
                if (order.status == OrderStatus::InProduction && order.slot)
                    order.lastProgressTime = order.slot->start;
                return order;
            }

            if (!item.at("deadline").is_null())
                order.deadline = number<SimTime>(item, "deadline");
            order.lastProgressTime = number<SimTime>(item, "lastProgressTime");
            for (const auto& op : array(item, "operations"))
                order.operations.push_back({order.id, number<OperationId>(op, "operation"),
                    number<EquipmentId>(op, "equipment"), number<EmployeeId>(op, "employee"),
                    readSlot(op.at("slot"))});
            return order;
        }

        Json writeOrder(const OrderSnapshot& order)
        {
            Json quality = nullptr;
            if (order.quality)
                quality = {{"defective", order.quality->defective}, {"accepted", order.quality->accepted},
                           {"scrapped", order.quality->scrapped}};
            Json operations = Json::array();
            for (const auto& op : order.operations)
                operations.push_back({{"operation", op.operation}, {"equipment", op.equipment},
                    {"employee", op.employee}, {"slot", writeSlot(op.slot)}});
            return {
                {"id", order.id}, {"product", order.product}, {"quantity", order.quantity},
                {"priority", enumName(order.priority)}, {"status", enumName(order.status)},
                {"earliestStart", order.earliestStart},
                {"slot", order.slot ? writeSlot(*order.slot) : Json(nullptr)},
                {"deadline", order.deadline ? Json(*order.deadline) : Json(nullptr)},
                {"lastProgressTime", order.lastProgressTime}, {"operations", std::move(operations)},
                {"quality", std::move(quality)}
            };
        }

        Warehouse readWarehouse(const Json& data)
        {
            Warehouse warehouse;
            for (const auto& item : array(data, "materials"))
            {
                const auto id = number<MaterialId>(item, "id");
                if (warehouse.materials().count(id))
                    throw StorageError("Повторяется идентификатор сырья");
                Material material(id, item.at("name").get<std::string>(), item.at("unit").get<std::string>(),
                                  number<Quantity>(item, "total"));
                for (const auto& reservation : array(item, "reservations"))
                {
                    const auto order = number<OrderId>(reservation, "order");
                    if (material.reservedFor(order))
                        throw StorageError("Повторяется резерв заказа");
                    material.reserve(order, number<Quantity>(reservation, "quantity"));
                }
                warehouse.addMaterial(material);
            }
            for (const auto& entry : array(data, "stock"))
            {
                const auto id = number<ProductId>(entry, "product");
                if (warehouse.products().count(id))
                    throw StorageError("Повторяется остаток изделия");
                warehouse.receiveProduct(id, number<Quantity>(entry, "quantity"));
            }
            return warehouse;
        }

        Json writeWarehouse(const Warehouse& warehouse)
        {
            Json materials = Json::array();
            for (const auto& [id, material] : warehouse.materials())
            {
                Json reservations = Json::array();
                for (const auto& [order, quantity] : material.reservations())
                    reservations.push_back({{"order", order}, {"quantity", quantity}});
                materials.push_back({{"id", id}, {"name", material.name()}, {"unit", material.unit()},
                    {"total", material.total()}, {"reservations", std::move(reservations)}});
            }
            Json stock = Json::array();
            for (const auto& [product, quantity] : warehouse.products())
                if (quantity != 0)
                    stock.push_back({{"product", product}, {"quantity", quantity}});
            return {{"materials", std::move(materials)}, {"stock", std::move(stock)}};
        }

        Product readProduct(const Json& item)
        {
            Product product(number<ProductId>(item, "id"), item.at("name").get<std::string>());
            for (const auto& part : array(item, "specification"))
            {
                const auto id = number<MaterialId>(part, "material");
                if (product.specification().count(id))
                    throw StorageError("Повторяется сырьё в спецификации");
                product.addMaterial(id, number<Quantity>(part, "perUnit"));
            }
            for (const auto& op : array(item, "route"))
                product.addOperation(Operation(number<OperationId>(op, "id"), op.at("name").get<std::string>(),
                    number<SimTime>(op, "durationMin"), equipmentType(op.at("equipmentType")),
                    qualification(op.at("qualification"))));
            return product;
        }

        Json writeProduct(const Product& product)
        {
            Json spec = Json::array();
            for (const auto& [id, amount] : product.specification())
                spec.push_back({{"material", id}, {"perUnit", amount}});
            Json route = Json::array();
            for (const auto& op : product.route())
                route.push_back({{"id", op.id()}, {"name", op.name()}, {"durationMin", op.durationMin()},
                    {"equipmentType", enumName(op.requiredEquipmentType())},
                    {"qualification", enumName(op.requiredQualification())}});
            return {{"id", product.id()}, {"name", product.name()},
                    {"specification", std::move(spec)}, {"route", std::move(route)}};
        }

        Event readEvent(const Json& item)
        {
            const auto& name = item.at("type").get_ref<const std::string&>();
            for (const auto& [type, label] : eventNames)
            {
                if (label != name) continue;
                Event event{number<SimTime>(item, "time"), type, item.at("description").get<std::string>()};
                if (!item.at("order").is_null()) event.order = number<OrderId>(item, "order");
                if (!item.at("equipment").is_null()) event.equipment = number<EquipmentId>(item, "equipment");
                return event;
            }
            throw StorageError("Неизвестный тип события журнала");
        }

        EnterpriseSnapshot decode(const Json& root)
        {
            const auto format = number<int>(root, "version");
            if (format < 1 || format > version)
                throw StorageError("Неподдерживаемая версия файла");
            EnterpriseSnapshot state;
            state.currentTime = number<SimTime>(root, "currentTime");
            if (format >= 4)
            {
                for (const auto& entry : array(root, "journal"))
                    state.journal.append(readEvent(entry));
            }
            for (const auto& item : array(root, "orders"))
            {
                const auto& order = state.orders.emplace_back(readOrder(item, format));
                // Необязательные данные последнего расчёта. Старые снимки их не содержат.
                if (item.contains("shortages"))
                    for (const auto& missing : array(item, "shortages"))
                        if (!state.shortages[order.id].emplace(number<MaterialId>(missing, "material"),
                                                                number<Quantity>(missing, "amount")).second)
                            throw StorageError("Повтор материала в дефиците заказа");
                if (item.contains("blocked"))
                {
                    const auto& reason = item.at("blocked");
                    state.blocked.emplace(order.id, ResourceShortage{
                        number<OperationId>(reason, "operation"), reason.at("noEquipment").get<bool>(),
                        reason.at("noEmployee").get<bool>()});
                }
            }
            if (format == 1)
                return state;

            state.warehouse = readWarehouse(root.at("warehouse"));
            for (const auto& item : array(root, "products"))
                state.products.push_back(readProduct(item));
            for (const auto& item : array(root, "equipment"))
            {
                auto& machine = state.equipment.emplace_back(number<EquipmentId>(item, "id"),
                                                              equipmentType(item.at("type")));
                const auto status = readEnum(item.at("state"), {
                    EquipmentState::Idle, EquipmentState::Busy, EquipmentState::Broken});
                if (status == EquipmentState::Busy) machine.occupy();
                if (status == EquipmentState::Broken) machine.breakDown();
                if (item.contains("availableFrom"))
                    state.downtime.equipmentUntil[machine.id()] = number<SimTime>(item, "availableFrom");
            }
            for (const auto& item : array(root, "employees"))
            {
                auto& employee = state.employees.emplace_back(number<EmployeeId>(item, "id"),
                    item.at("fio").get<std::string>(), qualification(item.at("qualification")));
                const auto status = readEnum(item.at("state"), {
                    EmployeeState::Free, EmployeeState::Busy, EmployeeState::Absent});
                if (status == EmployeeState::Busy) employee.occupy();
                if (status == EmployeeState::Absent) employee.markAbsent();
                if (item.contains("availableFrom"))
                    state.downtime.employeesUntil[employee.id()] = number<SimTime>(item, "availableFrom");
            }
            return state;
        }

        Json encode(const EnterpriseSnapshot& state)
        {
            Json root = {{"version", version}, {"currentTime", state.currentTime},
                         {"journal", Json::array()}, {"warehouse", writeWarehouse(state.warehouse)},
                         {"orders", Json::array()},
                         {"products", Json::array()}, {"equipment", Json::array()}, {"employees", Json::array()}};
            for (const auto& event : state.journal.entries())
                root["journal"].push_back({
                    {"time", event.time}, {"type", eventNames.at(event.type)}, {"description", event.description},
                    {"order", event.order ? Json(*event.order) : Json(nullptr)},
                    {"equipment", event.equipment ? Json(*event.equipment) : Json(nullptr)}
                });
            for (const auto& order : state.orders)
            {
                auto item = writeOrder(order);
                if (auto it = state.shortages.find(order.id); it != state.shortages.end())
                    for (const auto& [id, amount] : it->second)
                        item["shortages"].push_back({{"material", id}, {"amount", amount}});
                if (auto it = state.blocked.find(order.id); it != state.blocked.end())
                    item["blocked"] = {{"operation", it->second.operation},
                                       {"noEquipment", it->second.noEquipment},
                                       {"noEmployee", it->second.noEmployee}};
                root["orders"].push_back(std::move(item));
            }
            for (const auto& product : state.products)
                root["products"].push_back(writeProduct(product));
            for (const auto& machine : state.equipment)
            {
                root["equipment"].push_back({{"id", machine.id()}, {"type", enumName(machine.type())},
                                             {"state", enumName(machine.state())}});
                const auto& until = state.downtime.equipmentUntil;
                if (until.count(machine.id()))
                    root["equipment"].back()["availableFrom"] = until.at(machine.id());
            }
            for (const auto& employee : state.employees)
            {
                root["employees"].push_back({{"id", employee.id()}, {"fio", employee.fio()},
                    {"qualification", enumName(employee.qualification())}, {"state", enumName(employee.state())}});
                const auto& until = state.downtime.employeesUntil;
                if (until.count(employee.id()))
                    root["employees"].back()["availableFrom"] = until.at(employee.id());
            }
            return root;
        }
        // Отдельная папка рядом с файлом исключает перезапись чужого временного файла.
        void replaceFile(const fs::path& file, const std::string& contents)
        {
            auto dir = file;
            dir += ".tmp";
            const auto temp = dir / "snapshot.json";
            if (!fs::create_directory(dir))
                throw StorageError("Временная папка занята");
            try
            {
                std::ofstream output;
                output.exceptions(std::ios::failbit | std::ios::badbit);
                output.open(temp, std::ios::binary);
                output << contents << '\n';
                output.close();
                fs::rename(temp, file);
            }
            catch (...)
            {
                std::error_code ignored;
                fs::remove(temp, ignored);
                fs::remove(dir, ignored);
                throw;
            }
            std::error_code ignored;
            fs::remove(dir, ignored);
        }
    }

    JsonRepository::JsonRepository(std::filesystem::path file) : file_(std::move(file))
    {
    }

    void JsonRepository::save(const EnterpriseSnapshot& state) const
    {
        try
        {
            validate(state);
            replaceFile(file_, encode(state).dump(2));
        }
        catch (const Json::exception& error)
        {
            throw StorageError(std::string("Ошибка JSON: ") + error.what());
        }
        catch (const EnterpriseError& error)
        {
            throw StorageError(error.what());
        }
        catch (const std::system_error& error)
        {
            throw StorageError(std::string("Ошибка записи: ") + error.what());
        }
    }

    EnterpriseSnapshot JsonRepository::load() const
    {
        try
        {
            if (!fs::is_regular_file(file_))
                throw StorageError("Файл состояния не найден");
            std::ifstream input(file_, std::ios::binary);
            if (!input)
                throw StorageError("Не удалось открыть файл состояния");
            input.exceptions(std::ios::badbit);
            auto state = decode(Json::parse(input));
            validate(state);
            return state;
        }
        catch (const Json::exception& error)
        {
            throw StorageError(std::string("Ошибка JSON: ") + error.what());
        }
        catch (const EnterpriseError& error)
        {
            throw StorageError(error.what());
        }
        catch (const std::system_error& error)
        {
            throw StorageError(std::string("Ошибка чтения: ") + error.what());
        }
    }
}
