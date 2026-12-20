#include "core/Enterprise.h"
#include "core/Exceptions.h"

namespace pe
{
    std::string Enterprise::statusReport() const
    {
        return "Предприятие: данных пока нет";
    }

    SimTime Enterprise::currentTime() const
    {
        return currentTime_;
    }

    void Enterprise::advance(SimTime until)
    {
        if (until < currentTime_)
        {
            throw InvalidArgumentError("Заданное время меньше текущего");
        }

        currentTime_ = until;
    }

    OrderId Enterprise::createOrder(ProductId product, Quantity quantity, Priority priority)
    {
        // Реализация создания заказа
        return 0; // Заглушка
    }

    void Enterprise::planOrder(OrderId order)
    {
        // Реализация планирования заказа
    }

    void Enterprise::ReportEquipmentFailure(EquipmentId equipment)
    {
        // Реализация обработки отказа оборудования
    }

    void Enterprise::changePriority(OrderId order, Priority priority)
    {
        // Реализация изменения приоритета заказа
    }

    void postponeOrder(OrderId order, SimTime newstart)
    {
        // Реализация переноса заказа
    }
}