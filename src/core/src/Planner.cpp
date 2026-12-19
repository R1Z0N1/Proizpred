#include "Planner.h"
#include "core/Exceptions.h"
#include <algorithm>
#include <limits>
#include <queue>
#include <set>
#include <utility>

namespace pe
{
    namespace
    {
        // Проверка до умножения защищает и время, и количество сырья от переполнения.
        template<typename T>
        T batchTotal(T perUnit, Quantity count)
        {
            if (perUnit <= 0 || perUnit > std::numeric_limits<T>::max() / count)
                throw InvalidArgumentError("Недопустимая норма на единицу или размер партии");
            return perUnit * count;
        }

        MaterialAmounts findShortage(const MaterialAmounts& required, const MaterialAmounts& stock)
        {
            MaterialAmounts missing;
            for (const auto& [id, quantity] : required)
            {
                const auto it = stock.find(id);
                const Quantity available = it == stock.end() ? 0 : it->second;
                if (available < quantity)
                    missing[id] = quantity - available;
            }
            return missing;
        }
    }

    ProductionPlan Planner::buildPlan(SimTime now, std::vector<Order>& orders,
                                      const std::map<ProductId, ProductionRecipe>& recipes,
                                      const MaterialAmounts& stock) const
    {
        if (now < 0 || std::any_of(stock.begin(), stock.end(),
                                  [](const auto& item) { return item.second < 0; }))
            throw InvalidArgumentError("Время и остатки не могут быть отрицательными");

        SimTime freeAt = now;
        bool running = false;
        std::set<OrderId> ids;
        std::vector<std::size_t> pending;
        for (std::size_t i = 0; i < orders.size(); ++i)
        {
            const auto& order = orders[i];
            if (!ids.insert(order.id()).second)
                throw InvalidArgumentError("Повторяется номер заказа");
            if (order.status() == OrderStatus::InProduction)
            {
                if (running || order.slot()->start > now)
                    throw InvalidOrderStateError("Некорректная загрузка производственной линии");
                running = true;
                freeAt = std::max(now, order.slot()->finish);
            }
            if (order.status() == OrderStatus::New || order.status() == OrderStatus::Planned)
                pending.push_back(i);
        }

        // Отложенные заказы попадают в очередь только к разрешённому времени запуска.
        std::sort(pending.begin(), pending.end(), [&](std::size_t a, std::size_t b) {
            return orders[a].earliestStart() < orders[b].earliestStart();
        });
        auto lowerPriority = [&](std::size_t a, std::size_t b) {
            if (orders[a].priority() == orders[b].priority())
                return a > b;
            return orders[a].priority() < orders[b].priority();
        };
        std::priority_queue<std::size_t, std::vector<std::size_t>, decltype(lowerPriority)>
            ready(lowerPriority);

        ProductionPlan plan;
        auto remaining = stock;
        std::vector<std::optional<ProductionSlot>> assignments(orders.size());
        auto next = pending.begin();
        while (next != pending.end() || !ready.empty())
        {
            if (ready.empty())
                freeAt = std::max(freeAt, orders[*next].earliestStart());
            while (next != pending.end() && orders[*next].earliestStart() <= freeAt)
                ready.push(*next++);

            const auto index = ready.top();
            ready.pop();
            const auto& order = orders[index];
            const auto recipe = recipes.find(order.product());
            if (recipe == recipes.end())
                throw NotFoundError("Нет технологической карты для продукции");

            const SimTime duration = batchTotal(recipe->second.minutesPerUnit, order.quantity());
            MaterialAmounts required;
            for (const auto& [id, amount] : recipe->second.materialsPerUnit)
                required[id] = batchTotal(amount, order.quantity());

            auto missing = findShortage(required, remaining);
            if (!missing.empty())
            {
                plan.shortages.emplace(order.id(), std::move(missing));
                continue;
            }

            // Резервируем всю партию целиком только в локальной копии остатков.
            if (freeAt > std::numeric_limits<SimTime>::max() - duration)
                throw InvalidArgumentError("Время окончания выходит за пределы SimTime");
            for (const auto& [id, amount] : required)
                remaining.at(id) -= amount;
            const ProductionSlot slot{freeAt, freeAt + duration};
            assignments[index] = slot;
            plan.batches.push_back({order.id(), slot, std::move(required)});
            freeAt = slot.finish;
        }

        // До этого момента любая ошибка оставляет заказы нетронутыми.
        for (const auto i : pending)
            orders[i].setSlot(assignments[i]);
        return plan;
    }
}
