#include "core/Types.h"

namespace pe
{
    std::string_view toString(OrderStatus s)
    {
        switch(s)
        {
            case OrderStatus::New: return "New";
            case OrderStatus::Planned: return "Planned";
            case OrderStatus::InProduction: return "InProduction";
            case OrderStatus::QualityCheck: return "QualityCheck";
            case OrderStatus::InStock: return "InStock";
            case OrderStatus::Shipped: return "Shipped";
            case OrderStatus::Cancelled: return "Cancelled";
        }

        return "Unknown";
    }

    std::string_view toString(Priority p)
    {
        switch(p)
        {
            case Priority::Low: return "Low";
            case Priority::Normal: return "Normal";
            case Priority::High: return "High";
            case Priority::Urgent: return "Urgent";
        }

        return "Unknown";
    }

    std::string_view toString(EquipmentState s)
    {
        switch(s)
        {
            case EquipmentState::Idle: return "Idle";
            case EquipmentState::Busy: return "Busy";
            case EquipmentState::Broken: return "Broken";
        }

        return "Unknown";
    }

    std::string_view toString(EmployeeState s)
    {
        switch(s)
        {
            case EmployeeState::Free: return "Free";
            case EmployeeState::Busy: return "Busy";
            case EmployeeState::Absent: return "Absent";
        }

        return "Unknown";
    }

    std::string_view toString(Qualification q)
    {
        switch (q)
        {
            case Qualification::Apprentice: return "Apprentice";
            case Qualification::Worker:     return "Worker";
            case Qualification::Master:     return "Master";
        }
        return "Unknown";
    }

    std::string_view toString(EquipmentType t)
    {
        switch (t)
        {
            case EquipmentType::Lathe: return "Lathe";
            case EquipmentType::Mill:  return "Mill";
            case EquipmentType::Press: return "Press";
        }
        return "Unknown";
    }
}
