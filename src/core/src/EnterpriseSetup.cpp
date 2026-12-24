#include "core/Enterprise.h"
#include "core/Exceptions.h"

#include <algorithm>
#include <limits>
#include <utility>

namespace pe
{
    namespace
    {
        Id nextId(std::size_t count)
        {
            if (count >= std::numeric_limits<Id>::max())
                throw InvalidArgumentError("Исчерпан диапазон номеров");
            return static_cast<Id>(count + 1);
        }

        bool blank(const std::string& value)
        {
            return value.find_first_not_of(" \t\r\n") == std::string::npos;
        }
    }

    void Enterprise::create(const EnterpriseSetup& setup)
    {
        if (setup.materials.empty() || setup.equipment.empty() ||
            setup.employees.empty() || setup.products.empty())
            throw InvalidArgumentError("Для запуска нужны сырьё, станки, сотрудники и изделия");

        Enterprise next;
        next.appendCatalog(setup);
        *this = std::move(next);
    }

    void Enterprise::extend(const EnterpriseSetup& additions)
    {
        if (additions.materials.empty() && additions.equipment.empty() &&
            additions.employees.empty() && additions.products.empty())
            throw InvalidArgumentError("Нет данных для добавления");

        Enterprise next = *this;
        next.appendCatalog(additions);
        // Новая техника или сотрудник могут разблокировать уже рассчитанную очередь.
        if ((!additions.equipment.empty() || !additions.employees.empty()) &&
            (!blocked_.empty() || !shortages_.empty() ||
             std::any_of(orders_.begin(), orders_.end(), [](const Order& order) {
                 return order.status() == OrderStatus::Planned || order.status() == OrderStatus::InProduction;
             })))
            next.replan();
        *this = std::move(next);
    }

    void Enterprise::appendCatalog(const EnterpriseSetup& setup)
    {
        // В загруженном JSON номера могут быть разреженными и идти в любом порядке.
        Id materialId = 0, equipmentId = 0, employeeId = 0, productId = 0, operationId = 0;
        for (const auto& stock : warehouse_.materials()) materialId = std::max(materialId, stock.first);
        for (const auto& machine : equipment_) equipmentId = std::max(equipmentId, machine.id());
        for (const auto& worker : employees_) employeeId = std::max(employeeId, worker.id());
        for (const auto& item : products_)
        {
            productId = std::max(productId, item.id());
            for (const auto& step : item.route()) operationId = std::max(operationId, step.id());
        }
        for (const auto& stock : setup.materials)
        {
            if (blank(stock.name) || blank(stock.unit) || stock.total < 0)
                throw InvalidArgumentError("Проверьте название, единицу и остаток сырья");
            materialId = nextId(materialId);
            warehouse_.addMaterial(Material(materialId, stock.name, stock.unit, stock.total));
        }
        for (auto type : setup.equipment)
        {
            if (type < EquipmentType::Lathe || type > EquipmentType::Press)
                throw InvalidArgumentError("Неизвестный тип станка");
            equipmentId = nextId(equipmentId);
            equipment_.emplace_back(equipmentId, type);
        }
        for (const auto& worker : setup.employees)
        {
            if (blank(worker.name) || worker.qualification < Qualification::Apprentice ||
                worker.qualification > Qualification::Master)
                throw InvalidArgumentError("Проверьте ФИО и квалификацию сотрудника");
            employeeId = nextId(employeeId);
            employees_.emplace_back(employeeId, worker.name, worker.qualification);
        }
        for (const auto& item : setup.products)
        {
            if (blank(item.name) || item.route.empty() || item.materials.empty())
                throw InvalidArgumentError("Для изделия нужны название, сырьё и маршрут");
            productId = nextId(productId);
            auto& product = products_.emplace_back(productId, item.name);
            for (const auto& [id, amount] : item.materials)
            {
                if (!warehouse_.materials().count(id) || amount <= 0)
                    throw InvalidArgumentError("Проверьте номер и расход материала");
                product.addMaterial(id, amount);
            }
            for (const auto& step : item.route)
            {
                if (blank(step.name) || step.minutes <= 0 ||
                    step.qualification < Qualification::Apprentice || step.qualification > Qualification::Master)
                    throw InvalidArgumentError("Проверьте параметры операции");
                if (std::none_of(equipment_.begin(), equipment_.end(), [&](const auto& machine) {
                        return machine.type() == step.equipment;
                    }))
                    throw InvalidArgumentError("Нет станка для операции " + step.name);
                if (std::none_of(employees_.begin(), employees_.end(), [&](const auto& person) {
                        return person.qualification() >= step.qualification;
                    }))
                    throw InvalidArgumentError("Нет сотрудника для операции " + step.name);
                operationId = nextId(operationId);
                product.addOperation(Operation(operationId, step.name, step.minutes,
                                               step.equipment, step.qualification));
            }
        }
    }
}
