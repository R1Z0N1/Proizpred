#pragma once

#include "core/EventLog.h"
#include "core/IRepository.h"
#include "core/Planner.h"
#include <optional>
#include <string>
#include <vector>

namespace pe
{
    class Enterprise
    {
    public:
        // Пустое предприятие на минуте 0. Справочники поступают через load().
        Enterprise() = default;

        // Заменить состояние после успешной загрузки и начать новый журнал сеанса.
        void load(const IRepository& repository);
        // Сохранить заказы, склад, справочники, время и действующие простои.
        void save(const IRepository& repository) const;
        // Копия состояния для чтения. Изменения копии не влияют на предприятие.
        EnterpriseSnapshot snapshot() const;

        // Создать New для известного изделия и вернуть свободный номер.
        OrderId createOrder(ProductId product, Quantity quantity, Priority priority);
        // Срок готовности в минутах от начала симуляции, если он задан.
        OrderId createOrder(ProductId product, Quantity quantity, Priority priority,
                            std::optional<SimTime> deadline);
        // Проверить заказ и пересчитать общую очередь. Дефицит виден в statusReport().
        void planOrder(OrderId order);
        // Изменить приоритет до запуска и перераспределить резервы.
        void changePriority(OrderId order, Priority priority);
        // Отложить старт незапущенной партии без изменения срока готовности.
        void postponeOrder(OrderId order, SimTime newStart);
        // Отменить до запуска и вернуть резерв в свободный остаток.
        void cancelOrder(OrderId order);

        // Обработать запуски, завершения и возвраты до указанной минуты включительно.
        void advance(SimTime until);
        // Исключить станок до ремонта и переназначить оставшуюся работу.
        void reportEquipmentFailure(EquipmentId equipment);
        // Вернуть сломанный станок в планирование.
        void repairEquipment(EquipmentId equipment);
        // Внешний простой станка до заданной минуты или до resumeEquipment().
        void pauseEquipment(EquipmentId equipment, std::optional<SimTime> until = std::nullopt);
        // Завершить внешний простой станка вручную.
        void resumeEquipment(EquipmentId equipment);
        // Отсутствие сотрудника до заданной минуты или до returnEmployee().
        void reportEmployeeAbsence(EmployeeId employee, std::optional<SimTime> until = std::nullopt);
        // Вернуть отсутствующего или занятого вне плана сотрудника.
        void returnEmployee(EmployeeId employee);
        // Пополнить запас известного материала и пересчитать очередь.
        void restockMaterial(MaterialId material, Quantity amount);

        // Однократно принять годную часть партии либо отклонить всю партию.
        QualityResult checkQuality(OrderId order, Quantity defective);
        // Выдать со склада ровно принятое количество, только из InStock.
        void shipOrder(OrderId order);

        // Текущая минута симуляции.
        SimTime currentTime() const;
        // События сеанса по всем заданным условиям, включая границы времени.
        std::vector<Event> events(const EventFilter& filter = {}) const;
        // Расписание, задержки, состояние ресурсов и остатки в текстовом виде.
        std::string statusReport() const;

    private:
        void replan();
        void recordStatus(const Order& order, OrderStatus previous);
        void runUntil(SimTime until);
        void restoreEquipment(EquipmentId id);
        void restoreEmployee(EmployeeId id);

        SimTime currentTime_ = 0;
        std::vector<Order> orders_;
        Warehouse warehouse_;
        std::vector<Product> products_;
        std::vector<Equipment> equipment_;
        std::vector<Employee> employees_;
        ResourceDowntime downtime_;
        Planner planner_;
        EventLog log_;
        std::map<OrderId, MaterialAmounts> shortages_;
        std::map<OrderId, ResourceShortage> blocked_;
    };
}
