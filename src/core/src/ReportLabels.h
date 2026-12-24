#pragma once

#include "core/Types.h"

namespace pe
{
    // Пользовательские подписи отчёта и журнала. JSON использует исходные toString().
    inline const char* reportLabel(OrderStatus status)
    {
        switch (status)
        {
        case OrderStatus::New: return "Новый";
        case OrderStatus::Planned: return "Запланирован";
        case OrderStatus::InProduction: return "В производстве";
        case OrderStatus::QualityCheck: return "На контроле качества";
        case OrderStatus::InStock: return "На складе";
        case OrderStatus::Shipped: return "Отгружен";
        case OrderStatus::Cancelled: return "Отменён";
        }
        return "Неизвестный статус";
    }

    inline const char* reportLabel(Priority priority)
    {
        switch (priority)
        {
        case Priority::Low: return "низкий";
        case Priority::Normal: return "обычный";
        case Priority::High: return "высокий";
        case Priority::Urgent: return "срочный";
        }
        return "не задан";
    }
}
