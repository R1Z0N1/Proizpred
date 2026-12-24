#include "core/EventLog.h"
#include "core/Exceptions.h"

#include <utility>

namespace pe
{
    void EventLog::append(Event event)
    {
        if (event.time < 0 || (!entries_.empty() && event.time < entries_.back().time))
            throw InvalidArgumentError("Нарушен порядок времени в журнале");
        if (event.type < EventType::OrderCreated || event.type > EventType::QualityChecked)
            throw InvalidArgumentError("Неизвестный тип события");
        if (event.description.empty())
            throw InvalidArgumentError("Не указано описание события");
        entries_.push_back(std::move(event));
    }

    std::vector<Event> EventLog::filter(const EventFilter& criteria) const
    {
        if ((criteria.from && *criteria.from < 0) || (criteria.until && *criteria.until < 0) ||
            (criteria.from && criteria.until && *criteria.from > *criteria.until))
            throw InvalidArgumentError("Некорректный период журнала");

        std::vector<Event> result;
        for (const auto& event : entries_)
        {
            if (criteria.from && event.time < *criteria.from) continue;
            if (criteria.until && event.time > *criteria.until) break;
            if (criteria.type && event.type != *criteria.type) continue;
            if (criteria.order && event.order != criteria.order) continue;
            if (criteria.equipment && event.equipment != criteria.equipment) continue;
            result.push_back(event);
        }
        return result;
    }
}
