#include "core/Material.h"
#include "core/Exceptions.h"

namespace pe {

Material::Material(MaterialId id, std::string name, std::string unit, Quantity total)
    : id_(id), name_(std::move(name)), unit_(std::move(unit)), total_(total) {
    if (total_ < 0) {
        throw StorageError("Negative stock");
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
    if (amount <= 0) throw StorageError("Bad amount");
    total_ += amount;
}

void Material::reserve(OrderId order, Quantity amount) {
    if (amount <= 0) throw StorageError("Bad amount");
    if (amount > available()) throw NotEnoughMaterialError("Not enough material");
    reservations_by_order_[order] += amount;
    reserved_ += amount;
}

void Material::releaseReservation(OrderId order, Quantity amount) {
    auto it = reservations_by_order_.find(order);
    if (amount <= 0 || it == reservations_by_order_.end() || amount > it->second)
        throw StorageError("Bad release");
    it->second -= amount;
    if (it->second == 0) reservations_by_order_.erase(it);
    reserved_ -= amount;
}

void Material::consumeReserved(OrderId order, Quantity amount) {
    if (amount <= 0 || amount > reservedFor(order) || amount > total_) {
        throw NotEnoughMaterialError("Not enough reserved");
    }
    releaseReservation(order, amount);
    total_ -= amount;
}

} // namespace pe
