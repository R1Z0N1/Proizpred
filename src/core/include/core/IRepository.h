#pragma once

#include "core/Types.h"

#include <optional>
#include <vector>

namespace pe
{
    // Данные для обмена с ядром. Время указано в минутах.
    struct SlotSnapshot
    {
        SimTime start;
        SimTime finish;
    };

    struct OrderSnapshot
    {
        OrderId id;
        ProductId product;
        Quantity quantity;
        Priority priority;
        OrderStatus status;
        SimTime earliestStart = 0;
        std::optional<SlotSnapshot> slot = std::nullopt;
    };

    struct EnterpriseSnapshot
    {
        SimTime currentTime = 0;
        std::vector<OrderSnapshot> orders;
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
