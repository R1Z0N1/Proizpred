#include "core/Enterprise.h"
#include "ReportLabels.h"
#include "core/Exceptions.h"

#include <algorithm>
#include <limits>
#include <map>
#include <set>
#include <type_traits>
#include <utility>

namespace pe
{
    namespace
    {
        template<class T>
        T& findById(std::vector<T>& items, Id id, const char* name)
        {
            const auto it = std::find_if(items.begin(), items.end(),
                                         [id](const T& item) { return item.id() == id; });
            if (it == items.end())
                throw NotFoundError(std::string(name) + " №" + std::to_string(id) + " не найден");
            return *it;
        }

        void checkAddition(Quantity stock, Quantity amount)
        {
            if (amount <= 0 || stock > std::numeric_limits<Quantity>::max() - amount)
                throw InvalidArgumentError("Недопустимое пополнение склада");
        }

        std::optional<OrderId> activeOrder(const std::vector<Order>& orders, SimTime now,
                                           Id resource, Id PlannedOperation::*field)
        {
            for (const auto& order : orders)
                if (order.status() == OrderStatus::InProduction)
                    for (const auto& op : order.operations())
                        if (op.*field == resource && op.slot.start <= now && now < op.slot.finish)
                            return order.id();
            return std::nullopt;
        }

        std::string durationText(SimTime now, std::optional<SimTime> until)
        {
            if (until && *until <= now)
                throw InvalidArgumentError("Конец простоя должен быть позже текущей минуты");
            return until ? " до минуты " + std::to_string(*until) : " до возврата";
        }
    }

    // Команды с несколькими изменениями работают на копии. Фиксация состояния,
    // включая склад и журнал, не должна прерываться исключением.
    static_assert(std::is_nothrow_move_assignable_v<Enterprise>);

    void Enterprise::load(const IRepository& repository)
    {
        auto state = repository.load();
        Enterprise next;
        if (state.currentTime < 0)
            throw StorageError("Отрицательное время предприятия");
        if (!state.journal.entries().empty() && state.journal.entries().back().time > state.currentTime)
            throw StorageError("Событие журнала позже времени смены");
        next.log_ = std::move(state.journal);
        next.currentTime_ = state.currentTime;
        std::set<OrderId> ids;
        for (const auto& saved : state.orders)
        {
            if (!ids.insert(saved.id).second || saved.lastProgressTime > state.currentTime)
                throw StorageError("Повтор номера или неверная минута пересчёта заказа");
            auto& order = next.orders_.emplace_back(Order::fromSnapshot(saved));
            if (order.slot() &&
                ((order.status() == OrderStatus::Planned && order.slot()->start < state.currentTime) ||
                 (order.status() == OrderStatus::InProduction &&
                  (order.slot()->start > state.currentTime || order.slot()->finish < state.currentTime))))
                throw StorageError("Интервал заказа не соответствует текущей минуте");
        }
        // В sample_data.json занятость выполняемой операцией записана как Busy.
        // В планировщик передаём только внешнюю занятость, иначе он прервёт сам себя.
        for (const auto& order : next.orders_)
        {
            if (order.status() != OrderStatus::InProduction) continue;
            for (const auto& op : order.operations())
            {
                if (op.slot.start > state.currentTime || op.slot.finish <= state.currentTime) continue;
                auto& machine = findById(state.equipment, op.equipment, "Станок");
                auto& worker = findById(state.employees, op.employee, "Сотрудник");
                if (machine.state() == EquipmentState::Broken || worker.state() == EmployeeState::Absent ||
                    state.downtime.equipmentUntil.count(op.equipment) ||
                    state.downtime.employeesUntil.count(op.employee))
                    throw StorageError("Текущая операция назначена на недоступный ресурс");
                if (machine.state() == EquipmentState::Busy) machine.release();
                if (worker.state() == EmployeeState::Busy) worker.release();
            }
        }
        next.warehouse_ = std::move(state.warehouse);
        next.products_ = std::move(state.products);
        next.equipment_ = std::move(state.equipment);
        next.employees_ = std::move(state.employees);
        next.downtime_ = std::move(state.downtime);
        next.shortages_ = std::move(state.shortages);
        next.blocked_ = std::move(state.blocked);
        // Старые снимки остановленной смены не хранят причину простоя.
        // Восстанавливаем её на копии, не меняя интервалы, резервы или журнал.
        if (next.blocked_.empty() && !next.products_.empty() &&
            std::any_of(next.orders_.begin(), next.orders_.end(), [](const Order& order) {
                return order.status() == OrderStatus::InProduction && !order.slot();
            }))
        {
            auto orders = next.orders_;
            auto stock = next.warehouse_;
            auto preview = next.planner_.buildPlan(next.currentTime_, orders, next.products_, stock,
                                                   next.equipment_, next.employees_, next.downtime_);
            for (const auto& order : next.orders_)
            {
                const auto it = preview.blocked.find(order.id());
                if (it != preview.blocked.end() && !order.slot() && !next.shortages_.count(order.id()))
                    next.blocked_.insert(*it);
            }
        }
        *this = std::move(next);
    }

    EnterpriseSnapshot Enterprise::snapshot() const
    {
        EnterpriseSnapshot state{currentTime_, {}, warehouse_, products_, equipment_, employees_, downtime_,
                                 shortages_, blocked_, log_};
        for (const auto& order : orders_)
            state.orders.push_back(order.snapshot());
        return state;
    }

    void Enterprise::save(const IRepository& repository) const
    {
        repository.save(snapshot());
    }

    SimTime Enterprise::currentTime() const
    {
        return currentTime_;
    }

    std::vector<Event> Enterprise::events(const EventFilter& filter) const
    {
        return log_.filter(filter);
    }

    OrderId Enterprise::createOrder(ProductId product, Quantity quantity, Priority priority)
    {
        return createOrder(product, quantity, priority, std::nullopt);
    }

    OrderId Enterprise::createOrder(ProductId product, Quantity quantity, Priority priority,
                                    std::optional<SimTime> deadline)
    {
        const auto& item = findById(products_, product, "Вид продукции");
        // Невычислимая партия сорвала бы пересчёт всей очереди, даже при отмене другого заказа.
        item.earliestFinish(quantity, currentTime_);
        item.batchMaterials(quantity);
        OrderId last = 0;
        for (const auto& order : orders_)
            last = std::max(last, order.id());
        if (last == std::numeric_limits<OrderId>::max())
            throw InvalidArgumentError("Исчерпан диапазон номеров заказов");
        const OrderId id = last + 1;
        Enterprise next = *this;
        next.orders_.emplace_back(id, product, quantity, priority, deadline);
        next.log_.append({currentTime_, EventType::OrderCreated,
                          item.name() + ", заказано " + std::to_string(quantity) + " шт.", id});
        *this = std::move(next);
        return id;
    }

    void Enterprise::recordStatus(const Order& order, OrderStatus previous)
    {
        if (previous != order.status())
            log_.append({currentTime_, EventType::StatusChanged,
                         std::string(reportLabel(previous)) + " → " + std::string(reportLabel(order.status())),
                         order.id()});
    }

    void Enterprise::replan()
    {
        std::vector<OrderStatus> before;
        for (const auto& order : orders_)
            before.push_back(order.status());

        auto plan = planner_.buildPlan(currentTime_, orders_, products_, warehouse_,
                                       equipment_, employees_, downtime_);
        for (std::size_t i = 0; i < orders_.size(); ++i)
            recordStatus(orders_[i], before[i]);
        for (const auto& [id, missing] : plan.shortages)
        {
            const auto old = shortages_.find(id);
            if (old != shortages_.end() && old->second == missing)
                continue;
            std::string message = "Заказ ожидает сырья";
            for (const auto& [material, amount] : missing)
            {
                const auto& item = warehouse_.materials().at(material);
                message += ", " + item.name() + " " + std::to_string(amount) + " " + item.unit();
            }
            log_.append({currentTime_, EventType::MaterialShortage, message, id});
        }
        shortages_ = std::move(plan.shortages);
        blocked_ = std::move(plan.blocked);
    }

    void Enterprise::planOrder(OrderId id)
    {
        const auto status = findById(orders_, id, "Заказ").status();
        if (status != OrderStatus::New && status != OrderStatus::Planned)
            throw InvalidOrderStateError("Планировать можно только незапущенный заказ");
        Enterprise next = *this;
        next.replan();
        *this = std::move(next);
    }

    void Enterprise::changePriority(OrderId id, Priority priority)
    {
        Enterprise next = *this;
        auto& order = findById(next.orders_, id, "Заказ");
        const auto previous = order.status();
        const auto old = order.priority();
        order.changePriority(priority);
        if (old == priority) return;
        next.log_.append({currentTime_, EventType::PriorityChanged,
                          std::string(reportLabel(old)) + " → " + std::string(reportLabel(priority)), id});
        next.recordStatus(order, previous);
        next.replan();
        *this = std::move(next);
    }

    void Enterprise::postponeOrder(OrderId id, SimTime newStart)
    {
        Enterprise next = *this;
        auto& order = findById(next.orders_, id, "Заказ");
        const auto previous = order.status();
        order.postpone(newStart);
        next.log_.append({currentTime_, EventType::Postponed,
                          "Старт не ранее минуты " + std::to_string(newStart), id});
        next.recordStatus(order, previous);
        next.replan();
        *this = std::move(next);
    }

    void Enterprise::cancelOrder(OrderId id)
    {
        Enterprise next = *this;
        auto& order = findById(next.orders_, id, "Заказ");
        const auto previous = order.status();
        order.cancel();
        next.recordStatus(order, previous);
        next.replan();
        *this = std::move(next);
    }

    QualityResult Enterprise::checkQuality(OrderId id, Quantity defective)
    {
        Enterprise next = *this;
        auto& order = findById(next.orders_, id, "Заказ");
        const auto result = order.checkQuality(defective);
        if (result.accepted > 0)
        {
            checkAddition(next.warehouse_.productStock(order.product()), result.accepted);
            next.warehouse_.receiveProduct(order.product(), result.accepted);
        }
        std::string message = result.rejected() ? "Партия отклонена" : "Партия принята";
        message += ", брак " + std::to_string(defective) + ", принято " +
                   std::to_string(result.accepted) + ", списано " + std::to_string(result.scrapped);
        next.log_.append({currentTime_, EventType::QualityChecked, message, id});
        if (defective)
            next.log_.append({currentTime_, EventType::Defect, message, id});
        next.recordStatus(order, OrderStatus::QualityCheck);
        *this = std::move(next);
        return result;
    }

    void Enterprise::shipOrder(OrderId id)
    {
        Enterprise next = *this;
        auto& order = findById(next.orders_, id, "Заказ");
        order.ship();
        next.warehouse_.shipProduct(order.product(), order.quality()->accepted);
        next.recordStatus(order, OrderStatus::InStock);
        *this = std::move(next);
    }

    void Enterprise::reportEquipmentFailure(EquipmentId id)
    {
        Enterprise next = *this;
        auto& machine = findById(next.equipment_, id, "Станок");
        if (machine.state() == EquipmentState::Broken) return;
        machine.breakDown();
        next.downtime_.equipmentUntil.erase(id);
        next.log_.append({currentTime_, EventType::EquipmentFailure,
                          "Станок исключён из плана до ремонта",
                          activeOrder(orders_, currentTime_, id, &PlannedOperation::equipment), id});
        next.replan();
        *this = std::move(next);
    }

    void Enterprise::repairEquipment(EquipmentId id)
    {
        Enterprise next = *this;
        findById(next.equipment_, id, "Станок").repair();
        next.log_.append({currentTime_, EventType::ResourceRestored,
                          "Станок отремонтирован", std::nullopt, id});
        next.replan();
        *this = std::move(next);
    }

    void Enterprise::pauseEquipment(EquipmentId id, std::optional<SimTime> until)
    {
        Enterprise next = *this;
        findById(next.equipment_, id, "Станок").occupy();
        const auto text = durationText(currentTime_, until);
        if (until) next.downtime_.equipmentUntil[id] = *until;
        next.log_.append({currentTime_, EventType::Downtime,
                          "Простой станка" + text,
                          activeOrder(orders_, currentTime_, id, &PlannedOperation::equipment), id});
        next.replan();
        *this = std::move(next);
    }

    void Enterprise::restoreEquipment(EquipmentId id)
    {
        findById(equipment_, id, "Станок").release();
        downtime_.equipmentUntil.erase(id);
        log_.append({currentTime_, EventType::ResourceRestored,
                     "Простой станка завершён", std::nullopt, id});
    }

    void Enterprise::resumeEquipment(EquipmentId id)
    {
        Enterprise next = *this;
        next.restoreEquipment(id);
        next.replan();
        *this = std::move(next);
    }

    void Enterprise::reportEmployeeAbsence(EmployeeId id, std::optional<SimTime> until)
    {
        Enterprise next = *this;
        auto& employee = findById(next.employees_, id, "Сотрудник");
        const auto text = durationText(currentTime_, until);
        employee.markAbsent();
        if (until) next.downtime_.employeesUntil[id] = *until;
        else next.downtime_.employeesUntil.erase(id);
        next.log_.append({currentTime_, EventType::Downtime,
                          "Сотрудник №" + std::to_string(id) + " отсутствует" + text,
                          activeOrder(orders_, currentTime_, id, &PlannedOperation::employee)});
        next.replan();
        *this = std::move(next);
    }

    void Enterprise::restoreEmployee(EmployeeId id)
    {
        auto& employee = findById(employees_, id, "Сотрудник");
        if (employee.state() == EmployeeState::Busy) employee.release();
        else employee.markPresent();
        downtime_.employeesUntil.erase(id);
        log_.append({currentTime_, EventType::ResourceRestored,
                     "Сотрудник №" + std::to_string(id) + " вернулся"});
    }

    void Enterprise::returnEmployee(EmployeeId id)
    {
        Enterprise next = *this;
        next.restoreEmployee(id);
        next.replan();
        *this = std::move(next);
    }

    void Enterprise::restockMaterial(MaterialId id, Quantity amount)
    {
        const auto item = warehouse_.materials().find(id);
        if (item == warehouse_.materials().end())
            throw NotFoundError("Неизвестный материал");
        checkAddition(item->second.total(), amount);
        Enterprise next = *this;
        next.warehouse_.addMaterialStock(id, amount);
        next.log_.append({currentTime_, EventType::ResourceRestored,
                          "Материал №" + std::to_string(id) + ", поступило " +
                          std::to_string(amount) + " " + item->second.unit()});
        next.replan();
        *this = std::move(next);
    }

    void Enterprise::advance(SimTime until)
    {
        if (until < currentTime_)
            throw InvalidArgumentError("Заданное время меньше текущего");
        Enterprise next = *this;
        next.runUntil(until);
        *this = std::move(next);
    }

    void Enterprise::runUntil(SimTime until)
    {
        // Внутренние границы операций уже заданы интервалами [start, finish).
        // Состояние меняется только на границах партий и при возврате ресурсов.
        struct Minute
        {
            std::vector<Order*> finishes;
            std::vector<EquipmentId> machines;
            std::vector<EmployeeId> employees;
            std::vector<Order*> starts;
        };
        std::map<SimTime, Minute> schedule;
        for (auto& order : orders_)
        {
            const auto slot = order.slot();
            if (!slot) continue;
            const bool pending = order.status() == OrderStatus::Planned;
            if (pending && slot->start <= until)
                schedule[slot->start].starts.push_back(&order);
            if ((pending || order.status() == OrderStatus::InProduction) && slot->finish <= until)
                schedule[slot->finish].finishes.push_back(&order);
        }
        for (const auto& [id, end] : downtime_.equipmentUntil)
            if (end <= until) schedule[end].machines.push_back(id);
        for (const auto& [id, end] : downtime_.employeesUntil)
            if (end <= until) schedule[end].employees.push_back(id);

        for (const auto& [minute, changes] : schedule)
        {
            currentTime_ = minute;
            for (auto* order : changes.finishes)
            {
                order->finishProduction(minute);
                recordStatus(*order, OrderStatus::InProduction);
            }
            // Известные возвраты уже учтены в календаре планировщика.
            for (auto id : changes.machines) restoreEquipment(id);
            for (auto id : changes.employees) restoreEmployee(id);
            for (auto* order : changes.starts)
            {
                const auto& product = findById(products_, order->product(), "Вид продукции");
                planner_.startProduction(minute, *order, product, warehouse_);
                recordStatus(*order, OrderStatus::Planned);
            }
        }
        currentTime_ = until;
    }
}
