#include "core/Enterprise.h"
#include "ReportLabels.h"
#include "core/Exceptions.h"
#include <limits>

#include <algorithm>
#include <iomanip>
#include <map>
#include <sstream>

namespace pe
{
    namespace
    {
        // Для русского текста в UTF-8 ширина в байтах отличается от числа букв.
        std::string column(std::string text, std::size_t width)
        {
            const auto used = static_cast<std::size_t>(std::count_if(text.begin(), text.end(),
                [](unsigned char ch) { return (ch & 0xC0) != 0x80; }));
            if (used < width) text.append(width - used, ' ');
            return text;
        }

        const char* qualification(Qualification level)
        {
            switch (level)
            {
            case Qualification::Apprentice: return "ученик";
            case Qualification::Worker: return "рабочий";
            case Qualification::Master: return "мастер";
            }
            return "не указана";
        }

        const char* machineType(EquipmentType type)
        {
            switch (type)
            {
            case EquipmentType::Lathe: return "Токарный станок";
            case EquipmentType::Mill: return "Фрезерный станок";
            case EquipmentType::Press: return "Пресс";
            }
            return "Станок";
        }
    }

    std::string Enterprise::catalogReport() const
    {
        std::ostringstream out;
        out << "\n  СПРАВОЧНИКИ\n  " << std::string(64, '-') << "\n  Сырьё\n";
        std::map<MaterialId, const Material*> materials;
        for (const auto& [id, stock] : warehouse_.materials()) materials.emplace(id, &stock);
        for (const auto& [id, stock] : materials)
            out << "    №" << id << "  " << stock->name() << " (" << stock->unit() << ")\n";
        out << "\n  Станки\n";
        for (const auto& machine : equipment_)
            out << "    №" << machine.id() << "  " << machineType(machine.type()) << '\n';
        out << "\n  Сотрудники\n";
        for (const auto& worker : employees_)
            out << "    №" << worker.id() << "  " << worker.fio() << "  |  "
                << qualification(worker.qualification()) << '\n';
        out << "\n  Изделия и маршруты на одну штуку\n";
        for (const auto& product : products_)
        {
            out << "\n    №" << product.id() << "  " << product.name() << '\n';
            for (const auto& [id, amount] : product.specification())
            {
                const auto& stock = warehouse_.materials().at(id);
                out << "      " << stock.name() << "  " << amount << " " << stock.unit() << '\n';
            }
            for (const auto& step : product.route())
                out << "      №" << step.id() << "  " << step.name() << "  |  " << step.durationMin()
                    << " мин  |  " << machineType(step.requiredEquipmentType()) << "  |  "
                    << qualification(step.requiredQualification()) << '\n';
        }
        return out.str();
    }

    std::string Enterprise::statisticsReport() const
    {
        std::map<OrderStatus, std::size_t> counts;
        Quantity accepted = 0, scrapped = 0, shipped = 0;
        const auto add = [](Quantity& total, Quantity amount) {
            if (total > std::numeric_limits<Quantity>::max() - amount)
                throw InvalidArgumentError("Суммарное количество не помещается в отчёт");
            total += amount;
        };
        for (const auto& order : orders_)
        {
            ++counts[order.status()];
            if (!order.quality()) continue;
            add(accepted, order.quality()->accepted);
            add(scrapped, order.quality()->scrapped);
            if (order.status() == OrderStatus::Shipped) add(shipped, order.quality()->accepted);
        }
        std::ostringstream out;
        out << "\n  СТАТИСТИКА    |    Минута " << currentTime_ << "    |    Заказов " << orders_.size() << '\n';
        for (const auto& [status, count] : counts)
            out << "    " << column(reportLabel(status), 25) << count << '\n';
        out << "\n  По результатам контроля, шт.\n    Принято " << accepted
            << "    Списано " << scrapped << "    Отгружено " << shipped << '\n';
        return out.str();
    }

    std::string Enterprise::statusReport() const
    {
        return ordersReport() + resourcesReport();
    }

    std::string Enterprise::ordersReport(std::optional<OrderId> selected,
                                         std::optional<OrderStatus> status) const
    {
        const auto matches = [&](const Order& order) {
            return (!selected || order.id() == *selected) && (!status || order.status() == *status);
        };
        const auto count = std::count_if(orders_.begin(), orders_.end(), matches);
        if (selected && !count) throw NotFoundError("Заказ №" + std::to_string(*selected) + " не найден");
        std::ostringstream out;
        const std::string rule(74, '-');
        out << '\n' << rule << "\n  ПЛАН ПРОИЗВОДСТВА    |    Минута " << currentTime_
            << "    |    Заказов " << count << '\n' << rule << '\n';
        if (!count) out << "  Нет подходящих заказов.\n";
        std::map<ProductId, std::string> products;
        std::map<std::pair<ProductId, OperationId>, std::string> operations;
        for (const auto& product : products_)
        {
            products.emplace(product.id(), product.name());
            for (const auto& step : product.route())
                operations.emplace(std::make_pair(product.id(), step.id()), step.name());
        }
        for (const auto& order : orders_)
        {
            if (!matches(order)) continue;
            const auto id = order.id();
            const auto product = products.find(order.product());
            out << "\n  Заказ №" << id << "  |  ";
            if (product != products.end()) out << product->second << " ";
            out << "№" << order.product() << " × " << order.quantity() << " шт.  |  "
                << reportLabel(order.status());
            if (order.quality() && order.quality()->rejected()) out << " (партия отклонена)";
            out << "\n    Приоритет " << reportLabel(order.priority());
            if (order.earliestStart()) out << "  |  старт от " << order.earliestStart();
            if (order.deadline()) out << "  |  срок " << *order.deadline();
            if (const auto slot = order.slot())
            {
                out << "  |  план [" << slot->start << ", " << slot->finish << ")";
                if (order.deadline() && slot->finish > *order.deadline())
                    out << (slot->finish > currentTime_ ? "\n    ! Ожидаемая просрочка " : "\n    ! Фактическая просрочка ")
                        << slot->finish - *order.deadline() << " мин";
            }
            else if (order.status() == OrderStatus::InProduction)
                out << "  |  окончание неизвестно";

            if (const auto it = shortages_.find(id); it != shortages_.end())
            {
                out << "\n    ! Не запущен — не хватает сырья";
                for (const auto& [key, amount] : it->second)
                {
                    const auto& item = warehouse_.materials().at(key);
                    out << "  " << item.name() << " " << amount << " " << item.unit();
                }
            }
            if (const auto it = blocked_.find(id); it != blocked_.end())
            {
                out << "\n    ! Операция №" << it->second.operation;
                if (it->second.noEquipment) out << " — нет станка";
                if (it->second.noEmployee) out << (it->second.noEquipment ? ", нет сотрудника" : " — нет сотрудника");
            }
            if (const auto& result = order.quality())
                out << "\n    Контроль качества  |  брак " << result->defective << "  принято " << result->accepted
                    << "  списано " << result->scrapped;
            out << '\n';
            for (const auto& op : order.operations())
            {
                const bool active = order.status() == OrderStatus::InProduction &&
                                    op.slot.start <= currentTime_ && currentTime_ < op.slot.finish;
                const auto step = operations.find({order.product(), op.operation});
                const auto name = step == operations.end() ? "Операция" : step->second;
                const auto interval = "[" + std::to_string(op.slot.start) + ", " +
                                      std::to_string(op.slot.finish) + ")";
                out << (active ? "  > " : "    ") << column(interval, 13)
                    << "  " << column(name + " №" + std::to_string(op.operation), 19)
                    << "  станок №" << op.equipment << "  сотрудник №" << op.employee
                    << (active ? "  • сейчас" : "") << '\n';
            }
        }
        return out.str();
    }

    std::string Enterprise::resourcesReport() const
    {
        std::ostringstream out;
        const std::string rule(74, '-');
        auto machines = downtime_.equipmentUntil;
        auto workers = downtime_.employeesUntil;
        for (const auto& order : orders_)
        {
            if (order.status() != OrderStatus::InProduction) continue;
            for (const auto& op : order.operations())
            {
                if (op.slot.start > currentTime_ || currentTime_ >= op.slot.finish) continue;
                machines[op.equipment] = op.slot.finish;
                workers[op.employee] = op.slot.finish;
            }
        }
        out << '\n' << rule << "\n  РЕСУРСЫ\n" << rule << '\n';
        if (equipment_.empty() && employees_.empty()) out << "  Ресурсы не загружены.\n";
        for (const auto& machine : equipment_)
        {
            out << "  " << column("№" + std::to_string(machine.id()), 7)
                << column(machineType(machine.type()), 25) << " ";
            const auto it = machines.find(machine.id());
            if (it != machines.end()) out << "Занят до " << it->second;
            else if (machine.state() == EquipmentState::Broken) out << "Сломан";
            else out << (machine.state() == EquipmentState::Busy ? "Занят" : "Свободен");
            out << '\n';
        }
        for (const auto& worker : employees_)
        {
            out << "  " << column("№" + std::to_string(worker.id()), 7)
                << column(worker.fio(), 25) << " ";
            const auto it = workers.find(worker.id());
            if (worker.state() == EmployeeState::Absent) out << "Отсутствует";
            else if (it != workers.end() || worker.state() == EmployeeState::Busy) out << "Занят";
            else out << "Свободен";
            if (it != workers.end()) out << " до " << it->second;
            out << '\n';
        }

        out << '\n' << rule << "\n  СКЛАД\n" << rule;
        std::map<MaterialId, const Material*> materials;
        for (const auto& [id, item] : warehouse_.materials())
            materials.emplace(id, &item);
        if (materials.empty()) out << "\n  Сырьё не загружено.";
        else out << "\n  " << column("Сырьё", 28)
                 << "       Всего      Резерв    Свободно";
        for (const auto& [id, item] : materials)
            out << "\n  " << column("№" + std::to_string(id) + "  " + item->name() +
                                    " (" + item->unit() + ")", 28)
                << " " << std::setw(11) << item->total() << " " << std::setw(11) << item->reserved()
                << " " << std::setw(11) << item->available();
        if (!products_.empty()) out << "\n\n  Готовая продукция";
        for (const auto& item : products_)
            out << "\n  " << column("№" + std::to_string(item.id()) + "  " + item.name(), 28)
                << " " << std::setw(11) << warehouse_.productStock(item.id()) << " шт.";
        return out.str();
    }
}
