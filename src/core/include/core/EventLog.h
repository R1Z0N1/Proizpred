#pragma once

#include "core/Types.h"

#include <optional>
#include <string>
#include <vector>

namespace pe
{
    enum class EventType
    {
        OrderCreated, StatusChanged, EquipmentFailure, MaterialShortage,
        Defect, Postponed, PriorityChanged, Downtime, ResourceRestored, QualityChecked
    };

    struct Event
    {
        SimTime time;
        EventType type;
        std::string description;
        std::optional<OrderId> order = std::nullopt;
        std::optional<EquipmentId> equipment = std::nullopt;
    };

    struct EventFilter
    {
        std::optional<EventType> type;
        std::optional<OrderId> order;
        std::optional<EquipmentId> equipment;
        std::optional<SimTime> from;
        std::optional<SimTime> until;
    };

    class EventLog
    {
    public:
        // Добавляет запись в конец журнала. Время не может идти назад.
        void append(Event event);

        // Записи в порядке добавления, в том числе внутри одной минуты.
        const std::vector<Event>& entries() const noexcept { return entries_; }

        // Все заданные условия действуют одновременно, обе границы включены.
        std::vector<Event> filter(const EventFilter& criteria) const;

    private:
        std::vector<Event> entries_;
    };
}
