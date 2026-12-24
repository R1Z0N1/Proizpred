#pragma once

#include "core/Material.h"
#include "core/Types.h"

#include <unordered_map>

namespace pe {

class Warehouse {
public:
// Повтор номера отклоняется без изменения запаса и резервов.
// Для пополнения существующей позиции используйте addMaterialStock.
void addMaterial(const Material& material);
void addMaterialStock(MaterialId material_id, Quantity amount);
Quantity availableMaterial(MaterialId material_id) const;

void reserveMaterial(MaterialId material_id, OrderId order_id, Quantity amount);
void releaseMaterialReservation(MaterialId material_id, OrderId order_id, Quantity amount);
void consumeReservedMaterial(MaterialId material_id, OrderId order_id, Quantity amount);

void receiveProduct(ProductId product_id, Quantity amount);
Quantity productStock(ProductId product_id) const;
void shipProduct(ProductId product_id, Quantity amount);

// Содержимое склада для чтения без изменения остатков.
const auto& materials() const noexcept { return materials_; }
const auto& products() const noexcept { return products_; }

private:
const Material& findMaterial(MaterialId material_id) const;
Material& findMaterial(MaterialId material_id);

std::unordered_map<MaterialId, Material> materials_;
std::unordered_map<ProductId, Quantity> products_;
};

} // namespace pe
