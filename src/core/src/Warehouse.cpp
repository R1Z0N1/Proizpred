#include "core/Warehouse.h"
#include "core/Exceptions.h"
#include <limits>

namespace pe {

const Material& Warehouse::findMaterial(MaterialId material_id) const {
    auto it = materials_.find(material_id);
    if (it == materials_.end()) throw NotFoundError("Материал не найден");
    return it->second;
}

Material& Warehouse::findMaterial(MaterialId material_id) {
    auto it = materials_.find(material_id);
    if (it == materials_.end()) throw NotFoundError("Материал не найден");
    return it->second;
}

void Warehouse::addMaterial(const Material& material) {
    if (!materials_.try_emplace(material.id(), material).second)
        throw StorageError("Материал с таким номером уже существует");
}

void Warehouse::addMaterialStock(MaterialId material_id, Quantity amount) {
    findMaterial(material_id).addStock(amount);
}

Quantity Warehouse::availableMaterial(MaterialId material_id) const {
    return findMaterial(material_id).available();
}

void Warehouse::reserveMaterial(MaterialId material_id, OrderId order_id, Quantity amount) {
    findMaterial(material_id).reserve(order_id, amount);
}

void Warehouse::releaseMaterialReservation(MaterialId material_id, OrderId order_id, Quantity amount) {
    findMaterial(material_id).releaseReservation(order_id, amount);
}

void Warehouse::consumeReservedMaterial(MaterialId material_id, OrderId order_id, Quantity amount) {
    findMaterial(material_id).consumeReserved(order_id, amount);
}

void Warehouse::receiveProduct(ProductId product_id, Quantity amount) {
    if (amount <= 0) throw StorageError("Количество должно быть положительным");
    if (productStock(product_id) > std::numeric_limits<Quantity>::max() - amount)
        throw StorageError("Переполнение запаса продукции");
    products_[product_id] += amount;
}

Quantity Warehouse::productStock(ProductId product_id) const {
    auto it = products_.find(product_id);
    return it == products_.end() ? 0 : it->second;
}

void Warehouse::shipProduct(ProductId product_id, Quantity amount) {
    if (amount <= 0) throw StorageError("Количество должно быть положительным");
    auto it = products_.find(product_id);
    if (it == products_.end()) throw NotFoundError("Изделие не найдено");
    if (it->second < amount) throw NotEnoughMaterialError("Недостаточно готовой продукции");
    it->second -= amount;
}

} // namespace pe
