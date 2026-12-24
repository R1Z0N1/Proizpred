#include "core/EventLog.h"
#include "core/Exceptions.h"

#include <gtest/gtest.h>

namespace pe
{
    TEST(EventLogTest, PreservesOrderWithinMinute)
    {
        EventLog log;
        EXPECT_TRUE(log.entries().empty());
        log.append({0, EventType::OrderCreated, "Создан заказ", 1});
        log.append({5, EventType::EquipmentFailure, "Станок остановлен", 1, 3});
        log.append({5, EventType::Downtime, "Ожидание ремонта", 1, 3});
        ASSERT_EQ(log.entries().size(), 3u);
        EXPECT_EQ(log.entries()[1].description, "Станок остановлен");
        EXPECT_EQ(log.entries()[2].type, EventType::Downtime);
        EXPECT_FALSE(log.entries().front().equipment);
    }

    TEST(EventLogTest, CombinesFiltersWithInclusiveTimeBounds)
    {
        EventLog log;
        log.append({2, EventType::Downtime, "Простой", 1, 3});
        log.append({4, EventType::EquipmentFailure, "Поломка", 1, 3});
        log.append({4, EventType::Downtime, "Простой", 2, 3});
        log.append({4, EventType::Downtime, "Простой", 1, 4});
        log.append({4, EventType::Downtime, "Ожидание", 1, 3});
        log.append({5, EventType::Downtime, "Ожидание", 1, 3});
        log.append({6, EventType::ResourceRestored, "Ремонт завершён", std::nullopt, 3});
        EventFilter filter;
        EXPECT_EQ(log.filter(filter).size(), 7u);
        filter.order = 1;
        EXPECT_EQ(log.filter(filter).size(), 5u);
        filter.equipment = 3;
        filter.type = EventType::Downtime;
        filter.from = 4;
        filter.until = 5;
        const auto matches = log.filter(filter);
        ASSERT_EQ(matches.size(), 2u);
        EXPECT_EQ(matches.front().time, 4);
        EXPECT_EQ(matches.back().time, 5);
        filter.type = EventType::Defect;
        EXPECT_TRUE(log.filter(filter).empty());
        EXPECT_EQ(log.entries().size(), 7u);
    }

    TEST(EventLogTest, InvalidEventsDoNotEnterLog)
    {
        EventLog log;
        EXPECT_THROW(log.append({-1, EventType::StatusChanged, "Смена"}), InvalidArgumentError);
        log.append({2, EventType::Postponed, "Перенос", 1});
        EXPECT_THROW(log.append({1, EventType::PriorityChanged, "Поздно", 1}), InvalidArgumentError);
        EXPECT_THROW(log.append({3, EventType::Defect, ""}), InvalidArgumentError);
        EXPECT_THROW(log.append({3, static_cast<EventType>(99), "?"}), InvalidArgumentError);
        EventFilter filter;
        filter.from = 5;
        filter.until = 3;
        EXPECT_THROW(log.filter(filter), InvalidArgumentError);
        EXPECT_EQ(log.entries().size(), 1u);
    }
}
