#pragma once

#include "Order.h"
#include <map>
#include <vector>

namespace pe
{
    using MaterialAmounts = std::map<MaterialId, Quantity>;

    struct ProductionRecipe
    {
        SimTime minutesPerUnit = 0;
        MaterialAmounts materialsPerUnit;
    };

    struct PlannedBatch
    {
        OrderId order;
        ProductionSlot slot;
        MaterialAmounts materials;
    };

    struct ProductionPlan
    {
        std::vector<PlannedBatch> batches; // Предстоящие партии по времени запуска.
        std::map<OrderId, MaterialAmounts> shortages; // Сколько не хватает по каждому виду.
    };

    class Planner
    {
    public:
        // Пересчитать очередь после переноса, смены приоритета, отмены или изменения запасов.
        // Одна линия, без прерываний. При равном приоритете важен порядок в orders.
        // stock — остатки за вычетом уже выданного сырья. Сам склад здесь не меняется.
        // Обновляет только New и Planned. При ошибке сохраняет прежние назначения.
        ProductionPlan buildPlan(SimTime now, std::vector<Order>& orders,
                                 const std::map<ProductId, ProductionRecipe>& recipes,
                                 const MaterialAmounts& stock) const;
    };
}
