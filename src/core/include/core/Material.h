#pragma once

#include "core/Types.h"

#include <string>
#include <unordered_map>

namespace pe {

class Material {
public:
Material(MaterialId id, std::string name, std::string unit, Quantity total = 0);

MaterialId id() const noexcept;
const std::string& name() const noexcept;
const std::string& unit() const noexcept;

Quantity total() const noexcept;
Quantity reserved() const noexcept;
Quantity available() const noexcept;
Quantity reservedFor(OrderId order_id) const noexcept;

// Ненулевые резервы по заказам.
const auto& reservations() const noexcept { return reservations_by_order_; }

void addStock(Quantity amount);
void reserve(OrderId order_id, Quantity amount);
void releaseReservation(OrderId order_id, Quantity amount);
void consumeReserved(OrderId order_id, Quantity amount);

private:
MaterialId id_{0};
std::string name_;
std::string unit_;
Quantity total_{0};
Quantity reserved_{0};
std::unordered_map<OrderId, Quantity> reservations_by_order_;
};

} // namespace pe
