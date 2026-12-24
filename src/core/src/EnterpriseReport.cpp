#include "core/Enterprise.h"

#include <map>
#include <sstream>

namespace pe
{
    std::string Enterprise::statusReport() const
    {
        std::ostringstream out;
        out << "Минута " << currentTime_ << "\nЗаказы (" << orders_.size() << ")\n";
        // Занятость от плана вычисляем отдельно от внешних ограничений.
        auto machines = downtime_.equipmentUntil;
        auto workers = downtime_.employeesUntil;
        for (const auto& order : orders_)
        {
            const auto id = order.id();
            out << "№" << id << "  изделие №" << order.product() << " × " << order.quantity()
                << "  " << toString(order.priority()) << "  " << toString(order.status());
            if (order.earliestStart()) out << "  старт от " << order.earliestStart();
            if (order.deadline()) out << "  срок " << *order.deadline();
            if (const auto slot = order.slot())
            {
                out << "  [" << slot->start << ", " << slot->finish << ")";
                if (order.deadline() && slot->finish > *order.deadline())
                    out << "  просрочка " << slot->finish - *order.deadline() << " мин";
            }
            else if (order.status() == OrderStatus::InProduction)
                out << "  окончание неизвестно";

            if (const auto it = shortages_.find(id); it != shortages_.end())
            {
                out << "  не хватает";
                for (const auto& [key, amount] : it->second)
                {
                    const auto& item = warehouse_.materials().at(key);
                    out << "  " << item.name() << " " << amount << " " << item.unit();
                }
            }
            if (const auto it = blocked_.find(id); it != blocked_.end())
            {
                out << "  операция №" << it->second.operation;
                if (it->second.noEquipment) out << "  нет станка";
                if (it->second.noEmployee) out << "  нет сотрудника";
            }
            if (const auto& result = order.quality())
                out << "  брак " << result->defective << "  принято " << result->accepted
                    << "  списано " << result->scrapped;
            out << '\n';
            for (const auto& op : order.operations())
            {
                out << "  [" << op.slot.start << ", " << op.slot.finish << ")  операция №"
                    << op.operation << "  станок №" << op.equipment << "  сотрудник №" << op.employee << '\n';
                if (order.status() == OrderStatus::InProduction &&
                    op.slot.start <= currentTime_ && currentTime_ < op.slot.finish)
                {
                    machines[op.equipment] = op.slot.finish;
                    workers[op.employee] = op.slot.finish;
                }
            }
        }

        out << "Ресурсы\n";
        for (const auto& machine : equipment_)
        {
            out << "Станок №" << machine.id() << "  " << toString(machine.type()) << "  ";
            const auto it = machines.find(machine.id());
            if (it != machines.end()) out << "Busy до " << it->second;
            else out << toString(machine.state());
            out << '\n';
        }
        for (const auto& worker : employees_)
        {
            out << "Сотрудник №" << worker.id() << "  " << worker.fio() << "  ";
            const auto it = workers.find(worker.id());
            if (it != workers.end())
                out << (worker.state() == EmployeeState::Absent ? "Absent" : "Busy") << " до " << it->second;
            else out << toString(worker.state());
            out << '\n';
        }

        out << "Склад";
        std::map<MaterialId, const Material*> materials;
        for (const auto& [id, item] : warehouse_.materials())
            materials.emplace(id, &item);
        for (const auto& [id, item] : materials)
            out << "\n№" << id << "  " << item->name() << "  всего " << item->total()
                << "  резерв " << item->reserved() << "  свободно " << item->available() << " " << item->unit();
        for (const auto& item : products_)
            out << "\n№" << item.id() << "  " << item.name() << "  готово "
                << warehouse_.productStock(item.id()) << " шт.";
        return out.str();
    }
}
