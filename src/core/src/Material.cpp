#include "core/Material.h"
#include "core/Exceptions.h"
#include <limits>

namespace pe {

Material::Material(MaterialId id, std::string name, std::string unit, Quantity total)
    : id_(id), name_(std::move(name)), unit_(std::move(unit)), total_(total) {
    if (total_ < 0) {
        throw StorageError("Отрицательный складской остаток");
    }
}

MaterialId Material::id() const noexcept { return id_; }
const std::string& Material::name() const noexcept { return name_; }
const std::string& Material::unit() const noexcept { return unit_; }
Quantity Material::total() const noexcept { return total_; }
Quantity Material::reserved() const noexcept { return reserved_; }
Quantity Material::available() const noexcept { return total_ - reserved_; }
Quantity Material::reservedFor(OrderId order) const noexcept {
    const auto it = reservations_by_order_.find(order);
    return it == reservations_by_order_.end() ? 0 : it->second;
}

void Material::addStock(Quantity amount) {
    if (amount <= 0) throw StorageError("Количество должно быть положительным");
    if (total_ > std::numeric_limits<Quantity>::max() - amount) throw StorageError("Переполнение запаса сырья");
    total_ += amount;
}

void Material::reserve(OrderId order, Quantity amount) {
    if (amount <= 0) throw StorageError("Количество должно быть положительным");
    if (amount > available()) throw NotEnoughMaterialError("Недостаточно сырья");
    reservations_by_order_[order] += amount;
    reserved_ += amount;
}

void Material::releaseReservation(OrderId order, Quantity amount) {
    auto it = reservations_by_order_.find(order);
    if (amount <= 0 || it == reservations_by_order_.end() || amount > it->second)
        throw StorageError("Нельзя снять указанный резерв");
    it->second -= amount;
    if (it->second == 0) reservations_by_order_.erase(it);
    reserved_ -= amount;
}

void Material::consumeReserved(OrderId order, Quantity amount) {
    if (amount <= 0 || amount > reservedFor(order) || amount > total_) {
        throw NotEnoughMaterialError("Недостаточно сырья в резерве");
    }
    releaseReservation(order, amount);
    total_ -= amount;
}

} // namespace pe
