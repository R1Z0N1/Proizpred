#pragma once

#include "core/Types.h"
#include <optional>

namespace pe
{
    // Интервал загрузки линии в минутах [start, finish).
    struct ProductionSlot
    {
        SimTime start;
        SimTime finish;
    };

    class Order
    {
    public:
        // Новый заказ на положительное количество единиц продукции.
        Order(OrderId id, ProductId product, Quantity quantity, Priority priority);

        OrderId id() const noexcept { return id_; }
        ProductId product() const noexcept { return product_; }
        Quantity quantity() const noexcept { return quantity_; }
        Priority priority() const noexcept { return priority_; }
        OrderStatus status() const noexcept { return status_; }
        SimTime earliestStart() const noexcept { return earliestStart_; }
        std::optional<ProductionSlot> slot() const noexcept { return slot_; }

        // Изменения до запуска снимают старое назначение до пересчёта плана.
        void changePriority(Priority priority);
        void postpone(SimTime newStart);

        // Запуск в назначенную минуту, после выдачи сырья со склада.
        void startProduction(SimTime now);
        // Передать партию на контроль после окончания производства.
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
        OrderStatus status_ = OrderStatus::New;
        SimTime earliestStart_ = 0;
        std::optional<ProductionSlot> slot_;
    };
}
