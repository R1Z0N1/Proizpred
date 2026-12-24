#include "core/Order.h"
#include "core/Exceptions.h"

namespace pe
{
    namespace
    {
        void validatePriority(Priority priority)
        {
            if (priority < Priority::Low || priority > Priority::Urgent)
                throw InvalidArgumentError("Неизвестный приоритет заказа");
        }
    }

    Order::Order(OrderId id, ProductId product, Quantity quantity, Priority priority,
                 std::optional<SimTime> deadline)
        : id_(id), product_(product), quantity_(quantity), priority_(priority), deadline_(deadline)
    {
        if (quantity <= 0)
            throw InvalidArgumentError("Количество продукции должно быть положительным");
        if (deadline && *deadline < 0)
            throw InvalidArgumentError("Срок заказа не может быть отрицательным");
        validatePriority(priority);
    }

    OrderSnapshot Order::snapshot() const
    {
        return {id_, product_, quantity_, priority_, status_, earliestStart_, slot_,
                deadline_, operations_, lastProgressTime_, quality_};
    }

    Order Order::fromSnapshot(const OrderSnapshot& state)
    {
        Order order(state.id, state.product, state.quantity, state.priority, state.deadline);
        if (state.earliestStart < 0 || state.lastProgressTime < 0 ||
            state.status < OrderStatus::New || state.status > OrderStatus::Cancelled)
            throw InvalidArgumentError("Некорректное состояние заказа");

        const bool accepted = state.status == OrderStatus::InStock || state.status == OrderStatus::Shipped;
        const bool rejected = state.status == OrderStatus::Cancelled && state.quality.has_value();
        if (state.quality)
        {
            const auto expected = QualityControl::inspect(state.quantity, state.quality->defective);
            if (state.quality->accepted != expected.accepted || state.quality->scrapped != expected.scrapped ||
                (expected.rejected() ? !rejected : !accepted))
                throw InvalidArgumentError("Результат контроля не соответствует заказу");
        }
        else if (accepted)
            throw InvalidArgumentError("Нет результата контроля принятой партии");

        const bool unplanned = state.status == OrderStatus::New ||
                               (state.status == OrderStatus::Cancelled && !rejected);
        // При поломке у начатой партии может не быть известного времени окончания.
        if ((unplanned && (state.slot || !state.operations.empty())) ||
            (!unplanned && state.status != OrderStatus::InProduction && !state.slot))
            throw InvalidArgumentError("Интервал не соответствует статусу заказа");
        if (state.slot && (state.slot->start < state.earliestStart || state.slot->finish <= state.slot->start))
            throw InvalidArgumentError("Некорректный интервал производства");

        SimTime previous = state.earliestStart;
        for (const auto& op : state.operations)
        {
            if (op.order != state.id || op.slot.start < previous || op.slot.finish <= op.slot.start)
                throw InvalidArgumentError("Некорректная последовательность операций");
            previous = op.slot.finish;
        }
        if (state.slot && !state.operations.empty() &&
            (state.operations.front().slot.start != state.slot->start || previous != state.slot->finish))
            throw InvalidArgumentError("Операции не совпадают с интервалом заказа");

        order.status_ = state.status;
        order.earliestStart_ = state.earliestStart;
        order.slot_ = state.slot;
        order.operations_ = state.operations;
        order.lastProgressTime_ = state.lastProgressTime;
        order.quality_ = state.quality;
        return order;
    }

    void Order::requirePending() const
    {
        if (status_ != OrderStatus::New && status_ != OrderStatus::Planned)
            throw InvalidOrderStateError("Изменить можно только новый или запланированный заказ");
    }

    void Order::setSlot(std::optional<ProductionSlot> slot) noexcept
    {
        operations_.clear();
        slot_ = slot;
        status_ = slot ? OrderStatus::Planned : OrderStatus::New;
    }

    void Order::changePriority(Priority priority)
    {
        requirePending();
        validatePriority(priority);
        if (priority_ != priority)
        {
            priority_ = priority;
            setSlot(std::nullopt);
        }
    }

    void Order::postpone(SimTime newStart)
    {
        requirePending();
        if (newStart <= (slot_ ? slot_->start : earliestStart_))
            throw InvalidArgumentError("Перенос возможен только на более позднее время");
        earliestStart_ = newStart;
        setSlot(std::nullopt);
    }

    void Order::startProduction(SimTime now)
    {
        if (status_ != OrderStatus::Planned || now != slot_->start)
            throw InvalidOrderStateError("Для запуска нужен план на текущую минуту");
        lastProgressTime_ = now;
        status_ = OrderStatus::InProduction;
    }

    void Order::finishProduction(SimTime now)
    {
        if (status_ == OrderStatus::InProduction && now < lastProgressTime_)
            throw InvalidArgumentError("Время завершения раньше последнего пересчёта");
        if (status_ != OrderStatus::InProduction || !slot_ || now < slot_->finish)
            throw InvalidOrderStateError("Производство ещё не завершено");
        status_ = OrderStatus::QualityCheck;
    }

    QualityResult Order::checkQuality(Quantity defective)
    {
        if (status_ != OrderStatus::QualityCheck)
            throw InvalidOrderStateError("Партия не ожидает контроля качества");
        const auto result = QualityControl::inspect(quantity_, defective);
        quality_ = result;
        status_ = result.rejected() ? OrderStatus::Cancelled : OrderStatus::InStock;
        return result;
    }

    void Order::acceptIntoStock()
    {
        checkQuality(0);
    }

    void Order::ship()
    {
        if (status_ != OrderStatus::InStock)
            throw InvalidOrderStateError("Отгрузка возможна только со склада");
        status_ = OrderStatus::Shipped;
    }

    void Order::cancel()
    {
        requirePending();
        operations_.clear();
        slot_.reset();
        status_ = OrderStatus::Cancelled;
    }
}
