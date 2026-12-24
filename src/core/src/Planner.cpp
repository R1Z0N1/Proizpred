#include "core/Planner.h"
#include "core/Exceptions.h"
#include "core/Product.h"
#include "core/Warehouse.h"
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

        // Для заказов без срока сохраняется порядок поступления.
        bool precedes(const Order& a, const Order& b)
        {
            if (a.priority() != b.priority())
                return a.priority() > b.priority();
            if (a.deadline().has_value() != b.deadline().has_value())
                return a.deadline().has_value();
            return a.deadline() < b.deadline();
        }

        SimTime finishAt(SimTime start, SimTime duration)
        {
            if (start > std::numeric_limits<SimTime>::max() - duration)
                throw InvalidArgumentError("Время окончания выходит за пределы SimTime");
            return start + duration;
        }

        MaterialAmounts materialsFor(const MaterialAmounts& perUnit, Quantity count)
        {
            MaterialAmounts result;
            for (const auto& [id, amount] : perUnit)
                result[id] = batchTotal(amount, count);
            return result;
        }

        // Для каждого доступного ресурса храним ближайшую минуту освобождения.
        using Calendar = std::map<Id, SimTime>;

        template<class Resources, class State>
        Calendar makeCalendar(const Resources& resources, State available, SimTime now)
        {
            Calendar result;
            for (const auto& [id, resource] : resources)
            {
                if (resource.availableFrom < 0)
                    throw InvalidArgumentError("Время доступности не может быть отрицательным");
                if (resource.state == available)
                    result[id] = std::max(now, resource.availableFrom);
            }
            return result;
        }

        Calendar::const_iterator earliest(const Calendar& calendar, const std::vector<Id>& allowed)
        {
            auto best = calendar.end();
            for (const auto id : allowed)
            {
                const auto it = calendar.find(id);
                if (it != calendar.end() && (best == calendar.end() || it->second < best->second))
                    best = it;
            }
            return best;
        }

        struct Workshop
        {
            Calendar equipment;
            Calendar employees;

            void reserve(const PlannedOperation& op)
            {
                equipment.at(op.equipment) = op.slot.finish;
                employees.at(op.employee) = op.slot.finish;
            }

            bool canContinue(const PlannedOperation& op, SimTime now) const
            {
                const auto machine = equipment.find(op.equipment);
                const auto worker = employees.find(op.employee);
                return machine != equipment.end() && machine->second <= now &&
                       worker != employees.end() && worker->second <= now;
            }
        };

        // Черновик партии. Пока расчёт не закончен, исходные заказы не изменяются.
        struct Job
        {
            Order& order;
            const ProductionRoute& route;
            SimTime readyAt;
            std::size_t step = 0;
            std::size_t limit;
            SimTime worked = 0;
            std::vector<PlannedOperation> segments;
            MaterialAmounts materials;
            std::optional<std::size_t> batchIndex;

            Job(Order& source, const ProductionRoute& product, SimTime now)
                : order(source), route(product), readyAt(std::max(now, source.earliestStart())),
                  limit(product.steps.size())
            {
                if (route.steps.empty())
                    throw InvalidArgumentError("В маршруте нет операций");
                for (const auto& item : route.steps)
                    batchTotal(item.minutesPerUnit, order.quantity());
                if (order.status() != OrderStatus::InProduction)
                    materials = materialsFor(route.materialsPerUnit, order.quantity());
            }

            SimTime duration() const
            {
                return batchTotal(route.steps[step].minutesPerUnit, order.quantity());
            }
        };

        // Сохраняем прошлое и не прерываем исправную текущую операцию.
        // В момент поломки отрезаем только невыполненную часть. Она попадёт в очередь.
        void restoreProgress(Job& job, SimTime now, Workshop& workshop)
        {
            for (auto op : job.order.operations())
            {
                if (op.slot.start > now)
                    break;
                if (job.step >= job.limit || op.operation != job.route.steps[job.step].operation)
                    throw InvalidOrderStateError("Маршрут начатой партии изменился");
                if (op.slot.finish > now)
                {
                    if (workshop.canContinue(op, now))
                        workshop.reserve(op);
                    else if (op.slot.start == now)
                        break; // Остановка в минуту запуска: выполненной части ещё нет.
                    else
                        op.slot.finish = now;
                }
                const SimTime elapsed = op.slot.finish - op.slot.start;
                if (elapsed > job.duration() - job.worked)
                    throw InvalidOrderStateError("Изменилась длительность начатой операции");
                job.segments.push_back(op);
                job.readyAt = std::max(job.readyAt, op.slot.finish);
                job.worked += elapsed;
                if (job.worked == job.duration())
                {
                    ++job.step;
                    job.worked = 0;
                }
            }
        }

        // Не выдаём сырьё и не занимаем станки под заведомо невыполнимую партию.
        // Уже запущенная партия может дойти до первой недоступной операции.
        void checkResources(Job& job, const Workshop& workshop, ProductionPlan& plan)
        {
            for (auto i = job.step; i < job.limit; ++i)
            {
                const auto& step = job.route.steps[i];
                const bool noEquipment = earliest(workshop.equipment, step.equipment) == workshop.equipment.end();
                const bool noEmployee = earliest(workshop.employees, step.employees) == workshop.employees.end();
                if (noEquipment || noEmployee)
                {
                    plan.blocked.emplace(job.order.id(), ResourceShortage{step.operation, noEquipment, noEmployee});
                    job.limit = job.order.status() == OrderStatus::InProduction ? i : 0;
                    return;
                }
            }
        }

        // Каждую позицию запрашиваем со склада один раз за пересчёт.
        bool reserveMaterials(const Job& job, const WarehouseView& warehouse,
                              MaterialAmounts& remaining, ProductionPlan& plan)
        {
            for (const auto& item : job.materials)
            {
                const auto id = item.first;
                if (remaining.find(id) == remaining.end())
                {
                    const Quantity available = warehouse.available(id);
                    if (available < 0)
                        throw InvalidArgumentError("Отрицательный остаток на складе");
                    remaining.emplace(id, available);
                }
            }
            auto missing = findShortage(job.materials, remaining);
            if (!missing.empty())
            {
                plan.shortages.emplace(job.order.id(), std::move(missing));
                return false;
            }
            for (const auto& [id, amount] : job.materials)
                remaining.at(id) -= amount;
            return true;
        }

        struct Assignment
        {
            Job& job;
            SimTime start;
            EquipmentId equipment;
            EmployeeId employee;
        };

        // Выбираем самое раннее начало среди следующих операций всех партий.
        // Для равных минут действуют приоритет, срок и исходная очередь.
        std::optional<Assignment> nextAssignment(std::vector<Job>& jobs, const Workshop& workshop)
        {
            std::optional<Assignment> best;
            for (auto& job : jobs)
            {
                if (job.step >= job.limit)
                    continue;
                const auto& step = job.route.steps[job.step];
                const auto machine = earliest(workshop.equipment, step.equipment);
                const auto worker = earliest(workshop.employees, step.employees);
                // checkResources проверил наличие обоих ресурсов, меняется только время.
                const SimTime start = std::max({job.readyAt, machine->second, worker->second});
                if (!best || start < best->start ||
                    (start == best->start && precedes(job.order, best->job.order)))
                    best.emplace(Assignment{job, start, machine->first, worker->first});
            }
            return best;
        }
    }

    void Planner::startProduction(SimTime now, Order& order, const Product& product,
                                  Warehouse& warehouse) const
    {
        if (order.product() != product.id())
            throw InvalidArgumentError("Изделие не соответствует заказу");

        Order started = order;
        started.startProduction(now);
        const auto required = materialsFor(product.specification(), order.quantity());
        Warehouse issued = warehouse;
        for (const auto& [id, quantity] : required)
            issued.consumeReservedMaterial(id, order.id(), quantity);

        // Изменившаяся спецификация не должна оставить лишний резерв после запуска.
        for (const auto& item : issued.materials())
            if (item.second.reservedFor(order.id()) != 0)
                throw InvalidOrderStateError("Резерв не соответствует спецификации заказа");

        warehouse = std::move(issued);
        order = std::move(started);
    }

    ProductionPlan Planner::buildPlan(SimTime now, std::vector<Order>& orders,
                                      const std::map<ProductId, ProductionRoute>& routes,
                                      const WarehouseView& warehouse,
                                      const PlanningResources& resources) const
    {
        if (now < 0)
            throw InvalidArgumentError("Время не может быть отрицательным");
        Workshop workshop{makeCalendar(resources.equipment, EquipmentState::Idle, now),
                          makeCalendar(resources.employees, EmployeeState::Free, now)};
        ProductionPlan plan;
        std::set<OrderId> ids;
        std::vector<Job> jobs;
        for (auto& order : orders)
        {
            if (!ids.insert(order.id()).second)
                throw InvalidArgumentError("Повторяется номер заказа");
            const bool running = order.status() == OrderStatus::InProduction;
            if (!running && order.status() != OrderStatus::New && order.status() != OrderStatus::Planned)
                continue;
            const auto route = routes.find(order.product());
            if (route == routes.end())
                throw NotFoundError("Нет маршрута для продукции");
            auto& job = jobs.emplace_back(order, route->second, now);
            if (running)
            {
                if (now < order.lastProgressTime_ || (order.slot() && order.operations().empty()))
                    throw InvalidOrderStateError("Нельзя восстановить ход производства на эту минуту");
                restoreProgress(job, now, workshop);
                if (!job.segments.empty() && job.segments.back().slot.finish > now)
                    plan.operations.push_back(job.segments.back());
            }
            checkResources(job, workshop, plan);
        }
        std::sort(plan.operations.begin(), plan.operations.end(), [](const auto& a, const auto& b) {
            return a.slot.start < b.slot.start;
        });

        // N партий, K оставшихся операций, до A кандидатов на операцию, R ресурсов.
        // До K назначений и N отказов по сырью. Поиск назначений занимает
        // O((K + N) * N * (1 + A log(R + 1))), без перебора минут симуляции.
        // Начала не убывают, поэтому для каждого ресурса достаточно времени освобождения.
        MaterialAmounts remaining;
        while (auto next = nextAssignment(jobs, workshop))
        {
            auto& job = next->job;
            const bool launching = job.step == 0 && job.order.status() != OrderStatus::InProduction;
            if (launching && !reserveMaterials(job, warehouse, remaining, plan))
            {
                job.limit = 0;
                continue;
            }
            const auto finish = finishAt(next->start, job.duration() - job.worked);
            const PlannedOperation op{job.order.id(), job.route.steps[job.step].operation,
                                      next->equipment, next->employee, {next->start, finish}};
            // Порядок первых назначений уже учитывает время, приоритет и срок.
            if (launching)
            {
                job.batchIndex = plan.batches.size();
                plan.batches.push_back({job.order.id(), op.slot, std::move(job.materials)});
            }
            else if (job.batchIndex)
                plan.batches[*job.batchIndex].slot.finish = finish;

            workshop.reserve(op);
            plan.operations.push_back(op);
            job.segments.push_back(op);
            job.readyAt = finish;
            job.worked = 0;
            ++job.step;
        }

        // После всех проверок и выделений памяти обновляем заказы без исключений.
        for (auto& job : jobs)
        {
            std::optional<ProductionSlot> slot;
            if (job.step == job.route.steps.size())
                slot = ProductionSlot{job.segments.front().slot.start, job.segments.back().slot.finish};
            if (job.order.status() == OrderStatus::InProduction)
            {
                job.order.slot_ = slot;
                job.order.lastProgressTime_ = now;
            }
            else
                job.order.setSlot(slot);
            job.order.operations_ = std::move(job.segments);
        }
        return plan;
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
                if (running || !order.slot() || !order.operations().empty() || order.slot()->start > now)
                    throw InvalidOrderStateError("Некорректная загрузка производственной линии");
                running = true;
                freeAt = std::max(now, order.slot()->finish);
            }
            if (order.status() == OrderStatus::New || order.status() == OrderStatus::Planned)
                pending.push_back(i);
        }

        // Для одной линии сортировка и очередь дают O(N log N) без учёта проверки сырья.
        // Отложенные заказы попадают в очередь только к разрешённому времени запуска.
        std::sort(pending.begin(), pending.end(), [&](std::size_t a, std::size_t b) {
            return orders[a].earliestStart() < orders[b].earliestStart();
        });
        auto lowerPriority = [&](std::size_t a, std::size_t b) {
            if (precedes(orders[a], orders[b]))
                return false;
            return precedes(orders[b], orders[a]) || a > b;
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
            auto required = materialsFor(recipe->second.materialsPerUnit, order.quantity());

            auto missing = findShortage(required, remaining);
            if (!missing.empty())
            {
                plan.shortages.emplace(order.id(), std::move(missing));
                continue;
            }

            // Резервируем всю партию целиком только в локальной копии остатков.
            for (const auto& [id, amount] : required)
                remaining.at(id) -= amount;
            const ProductionSlot slot{freeAt, finishAt(freeAt, duration)};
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
