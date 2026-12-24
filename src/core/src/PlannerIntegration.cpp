#include "core/Planner.h"
#include "core/Employee.h"
#include "core/Equipment.h"
#include "core/Exceptions.h"
#include "core/Product.h"
#include "core/Warehouse.h"
#include <algorithm>
#include <set>
#include <type_traits>
#include <utility>

namespace pe
{
    namespace
    {
        class StockView final : public WarehouseView
        {
        public:
            explicit StockView(const Warehouse& warehouse) : warehouse_(warehouse) {}

            Quantity available(MaterialId id) const override
            {
                return warehouse_.availableMaterial(id);
            }

        private:
            const Warehouse& warehouse_;
        };

        // Справочники могут прийти в любом порядке. При равной доступности выбираем
        // меньший ID, поэтому обход кандидатов всегда идёт по упорядоченному индексу.
        template<class T>
        std::map<Id, const T*> byId(const std::vector<T>& items)
        {
            std::map<Id, const T*> result;
            for (const auto& item : items)
                if (!result.emplace(item.id(), &item).second)
                    throw InvalidArgumentError("Повторяется идентификатор в справочнике");
            return result;
        }

        template<class T, class Availability>
        void fillCalendar(const std::map<Id, const T*>& index,
                          const std::map<Id, SimTime>& downtime,
                          std::map<Id, Availability>& calendar)
        {
            for (const auto& [id, resource] : index)
                calendar.emplace(id, Availability{resource->state(), 0});
            for (const auto& [id, until] : downtime)
            {
                const auto it = calendar.find(id);
                if (it == calendar.end())
                    throw NotFoundError("Неизвестный ресурс в списке простоев");
                // Известный конец простоя уточняет Busy/Absent, но не отменяет поломку.
                if constexpr (std::is_same_v<T, Equipment>)
                {
                    if (it->second.state != EquipmentState::Broken)
                        it->second.state = EquipmentState::Idle;
                }
                else
                    it->second.state = EmployeeState::Free;
                it->second.availableFrom = until;
            }
        }

        ProductionRoute makeRoute(const Product& product,
                                  const std::map<EquipmentId, const Equipment*>& machines,
                                  const std::map<EmployeeId, const Employee*>& workers)
        {
            ProductionRoute route;
            route.materialsPerUnit = product.specification();
            for (const auto& op : product.route())
            {
                RouteStep step{op.id(), op.durationMin(), {}, {}};
                for (const auto& [id, machine] : machines)
                    if (machine->type() == op.requiredEquipmentType())
                        step.equipment.push_back(id);
                for (const auto& [id, worker] : workers)
                    if (worker->qualification() >= op.requiredQualification())
                        step.employees.push_back(id);
                route.steps.push_back(std::move(step));
            }
            return route;
        }

        void releasePending(const std::vector<Order>& orders, const Warehouse& original,
                            Warehouse& draft)
        {
            std::set<OrderId> pending;
            for (const auto& order : orders)
            {
                // Перенос и смена приоритета уже могли вернуть заказ в New.
                if (order.status() == OrderStatus::New || order.status() == OrderStatus::Planned ||
                    (order.status() == OrderStatus::Cancelled && !order.quality()))
                    pending.insert(order.id());
            }
            for (const auto& [id, material] : original.materials())
                for (const auto& [order, quantity] : material.reservations())
                    if (pending.count(order))
                        draft.releaseMaterialReservation(id, order, quantity);
        }
    }

    ProductionPlan Planner::buildPlan(SimTime now, std::vector<Order>& orders,
                                      const std::vector<Product>& products, Warehouse& warehouse,
                                      const std::vector<Equipment>& equipment,
                                      const std::vector<Employee>& employees,
                                      const ResourceDowntime& downtime) const
    {
        const auto machines = byId(equipment);
        const auto workers = byId(employees);
        PlanningResources resources;
        fillCalendar(machines, downtime.equipmentUntil, resources.equipment);
        fillCalendar(workers, downtime.employeesUntil, resources.employees);

        std::map<ProductId, ProductionRoute> routes;
        for (const auto& [id, product] : byId(products))
            routes.emplace(id, makeRoute(*product, machines, workers));

        Warehouse draft = warehouse;
        releasePending(orders, warehouse, draft);
        auto planned = orders;
        auto plan = buildPlan(now, planned, routes, StockView(draft), resources);
        for (const auto& batch : plan.batches)
            for (const auto& [material, amount] : batch.materials)
                draft.reserveMaterial(material, batch.order, amount);

        // Фиксируем план и резервы вместе, сохраняя ссылки на сами заказы.
        static_assert(std::is_nothrow_move_assignable_v<Warehouse>);
        static_assert(std::is_nothrow_move_assignable_v<Order>);
        warehouse = std::move(draft);
        std::move(planned.begin(), planned.end(), orders.begin());
        return plan;
    }
}
