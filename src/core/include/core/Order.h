#pragma once

#include "core/Types.h"
#include <optional>
#include <vector>

namespace pe
{
    // Интервал в минутах [start, finish).
    struct ProductionSlot
    {
        SimTime start;
        SimTime finish;
    };

    // При остановке одна операция может состоять из нескольких отрезков работы.
    struct PlannedOperation
    {
        OrderId order;
        OperationId operation;
        EquipmentId equipment;
        EmployeeId employee;
        ProductionSlot slot;
    };

    class Order
    {
    public:
        // Срок готовности задаётся в минутах симуляции и не меняется при переносе запуска.
        Order(OrderId id, ProductId product, Quantity quantity, Priority priority,
              std::optional<SimTime> deadline = std::nullopt);

        OrderId id() const noexcept { return id_; }
        ProductId product() const noexcept { return product_; }
        Quantity quantity() const noexcept { return quantity_; }
        Priority priority() const noexcept { return priority_; }
        OrderStatus status() const noexcept { return status_; }
        SimTime earliestStart() const noexcept { return earliestStart_; }
        std::optional<SimTime> deadline() const noexcept { return deadline_; }

        // Для остановленной партии без ресурса время окончания пока неизвестно.
        std::optional<ProductionSlot> slot() const noexcept { return slot_; }
        // Выполненные отрезки и оставшиеся назначения в порядке операций.
        const std::vector<PlannedOperation>& operations() const noexcept { return operations_; }

        // Изменения до запуска снимают старое назначение до пересчёта плана.
        void changePriority(Priority priority);
        void postpone(SimTime newStart);

        // Запуск в назначенную минуту, после выдачи сырья со склада.
        void startProduction(SimTime now);
        // Передать партию на контроль после окончания всех операций.
        void finishProduction(SimTime now);
        // Принять проверенную партию на склад.
        void acceptIntoStock();
        // Отгрузить готовую партию со склада.
        void ship();
        // Отменить заказ до запуска в производство.
        void cancel();

    private:
        friend class Planner;
        void requirePending() const;
        void setSlot(std::optional<ProductionSlot> slot) noexcept;

        OrderId id_;
        ProductId product_;
        Quantity quantity_;
        Priority priority_;
        std::optional<SimTime> deadline_;
        OrderStatus status_ = OrderStatus::New;
        SimTime earliestStart_ = 0;
        std::optional<ProductionSlot> slot_;
        std::vector<PlannedOperation> operations_;
        SimTime lastProgressTime_ = 0;
    };
}
