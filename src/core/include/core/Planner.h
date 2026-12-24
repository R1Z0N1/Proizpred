#pragma once

#include "core/Order.h"
#include "core/ResourceDowntime.h"
#include <map>
#include <vector>

namespace pe
{
    class Warehouse;
    class Product;
    class Equipment;
    class Employee;

    using MaterialAmounts = std::map<MaterialId, Quantity>;

    // Склад сообщает свободное количество без уже выданного сырья.
    // Реализация может делегировать запрос Warehouse, списание выполняется при запуске.
    class WarehouseView
    {
    public:
        virtual ~WarehouseView() = default;
        virtual Quantity available(MaterialId material) const = 0;
    };

    struct RouteStep
    {
        OperationId operation;
        SimTime minutesPerUnit;
        std::vector<EquipmentId> equipment; // Взаимозаменяемые станки.
        std::vector<EmployeeId> employees;  // Допущенные к операции сотрудники.
    };

    struct ProductionRoute
    {
        std::vector<RouteStep> steps; // Последовательно для всей партии.
        MaterialAmounts materialsPerUnit;
    };

    // Снимок внешних ограничений. Загрузку из своего плана Planner учитывает сам.
    // Для известного конца простоя задают Idle/Free и availableFrom.
    // При неизвестном конце Busy/Broken/Absent исключают ресурс до нового снимка.
    struct EquipmentAvailability
    {
        EquipmentState state = EquipmentState::Idle;
        SimTime availableFrom = 0;
    };

    struct EmployeeAvailability
    {
        EmployeeState state = EmployeeState::Free;
        SimTime availableFrom = 0;
    };

    struct PlanningResources
    {
        std::map<EquipmentId, EquipmentAvailability> equipment;
        std::map<EmployeeId, EmployeeAvailability> employees;
    };

    struct ResourceShortage
    {
        OperationId operation;
        bool noEquipment;
        bool noEmployee;
    };

    struct PlannedBatch
    {
        OrderId order;
        ProductionSlot slot;
        MaterialAmounts materials;
    };

    struct ProductionPlan
    {
        std::vector<PlannedBatch> batches; // Только партии, которые предстоит запустить.
        std::map<OrderId, MaterialAmounts> shortages;
        std::map<OrderId, ResourceShortage> blocked;
        std::vector<PlannedOperation> operations; // Текущие и будущие отрезки по времени.
    };

    // Укрупнённая карта для прежнего режима одной линии без назначений.
    struct ProductionRecipe
    {
        SimTime minutesPerUnit = 0;
        MaterialAmounts materialsPerUnit;
    };

    class Planner
    {
    public:
        // Построить маршруты по каталогу и заменить резервы переданных заказов.
        // Передавать всю очередь, включая начатые и только что отменённые заказы.
        // Занятость планом учитывается по операциям. Busy означает внешнюю занятость.
        // При ошибке заказы и склад сохраняют состояние на момент вызова.
        ProductionPlan buildPlan(SimTime now, std::vector<Order>& orders,
                                 const std::vector<Product>& products, Warehouse& warehouse,
                                 const std::vector<Equipment>& equipment,
                                 const std::vector<Employee>& employees,
                                 const ResourceDowntime& downtime = {}) const;

        // Списать полный резерв со склада и запустить партию в назначенную минуту.
        void startProduction(SimTime now, Order& order, const Product& product,
                             Warehouse& warehouse) const;

        // Вызывать в момент события с актуальными остатками и доступностью ресурсов.
        // Для начатых партий сохраняется выполненная работа. Маршрут до конца партии
        // должен оставаться тем же. Сначала приоритет, затем ближайший срок и очередь.
        ProductionPlan buildPlan(SimTime now, std::vector<Order>& orders,
                                 const std::map<ProductId, ProductionRoute>& routes,
                                 const WarehouseView& warehouse,
                                 const PlanningResources& resources) const;

        // Совместимость с планом одной линии. Не смешивать режимы для начатой партии.
        ProductionPlan buildPlan(SimTime now, std::vector<Order>& orders,
                                 const std::map<ProductId, ProductionRecipe>& recipes,
                                 const MaterialAmounts& stock) const;
    };
}
