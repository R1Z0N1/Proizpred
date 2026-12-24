#pragma once

#include "core/Employee.h"
#include "core/EventLog.h"
#include "core/Equipment.h"
#include "core/Order.h"
#include "core/Product.h"
#include "core/Planner.h"
#include "core/ResourceDowntime.h"
#include "core/Warehouse.h"

#include <vector>

namespace pe
{
    using SlotSnapshot = ProductionSlot;

    struct EnterpriseSnapshot
    {
        SimTime currentTime = 0;
        std::vector<OrderSnapshot> orders;
        Warehouse warehouse{};
        std::vector<Product> products{};
        std::vector<Equipment> equipment{};
        std::vector<Employee> employees{};
        ResourceDowntime downtime{};
        std::map<OrderId, MaterialAmounts> shortages{};
        std::map<OrderId, ResourceShortage> blocked{};
        EventLog journal{};
    };

    class IRepository
    {
    public:
        virtual ~IRepository() = default;

        // Сохраняет снимок целиком. При ошибке выбрасывает StorageError.
        virtual void save(const EnterpriseSnapshot& state) const = 0;

        // Возвращает проверенный снимок или выбрасывает StorageError.
        virtual EnterpriseSnapshot load() const = 0;
    };
}
