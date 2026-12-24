#pragma once

#include "core/Types.h"
#include <map>

namespace pe
{
    // Известная минута окончания внешнего простоя для каждого ресурса.
    // Уточняет Busy/Absent. Станок Broken всё равно требует repair().
    struct ResourceDowntime
    {
        std::map<EquipmentId, SimTime> equipmentUntil;
        std::map<EmployeeId, SimTime> employeesUntil;
    };
}
