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
    enum class Qualification{Apprentice,Worker,Master};
    enum class EquipmentType{Lathe,Mill,Press};

    std::string_view toString(OrderStatus s);

    std::string_view toString(Priority p);

    std::string_view toString(EquipmentState s);

    std::string_view toString(EmployeeState s);

    std::string_view toString(Qualification q);

    std::string_view toString(EquipmentType t);
}
