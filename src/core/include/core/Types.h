#pragma once
#include <cstdint>
#include <string_view>

namespace pe
{
    using Id=std::uint32_t;
    using OrderId=Id;
    using ProductId=Id;
    using MaterialId=Id;
    using OperationId=Id;
    using EquipmentId=Id;
    using EmployeeId=Id;

    using Quantity=std::int64_t;
    using SimTime=std::int64_t;

    enum class Priority {Low,Normal,High,Urgent};

    enum class OrderStatus
    {
    New,           // создан
    Planned,       // есть производственный план
    InProduction,  // идёт производство
    QualityCheck,  // на контроле качества
    InStock,       // готовая продукция на складе
    Shipped,       // отгружен
    Cancelled      // отменён
    };

    enum class EquipmentState{Idle,Busy,Broken};
    enum class EmployeeState{Free,Busy,Absent};

    inline std::string_view toString(OrderStatus s)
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
}