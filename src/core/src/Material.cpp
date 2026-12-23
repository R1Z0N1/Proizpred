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
Quantity Material::reservedFor(OrderId) const noexcept { return reserved_; }

void Material::addStock(Quantity amount) {
    if (amount <= 0) throw StorageError("Bad amount");
    total_ += amount;
}

void Material::reserve(OrderId, Quantity amount) {
    if (amount <= 0) throw StorageError("Bad amount");
    if (amount > available()) throw NotEnoughMaterialError("Not enough material");
    reserved_ += amount;
}

void Material::releaseReservation(OrderId, Quantity amount) {
    if (amount <= 0 || amount > reserved_) throw StorageError("Bad release");
    reserved_ -= amount;
}

void Material::consumeReserved(OrderId, Quantity amount) {
    if (amount <= 0 || amount > reserved_ || amount > total_) {
        throw NotEnoughMaterialError("Not enough reserved");
    }
    reserved_ -= amount;
    total_ -= amount;
}

} // namespace pe
