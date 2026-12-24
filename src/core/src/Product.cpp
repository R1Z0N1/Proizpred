#include "core/Product.h"
#include "core/Exceptions.h"
#include <limits>

namespace pe
{

Product::Product(ProductId id, std::string name)
    : id_(id), name_(std::move(name))
{
}

ProductId Product::id() const noexcept { return id_; }
const std::string& Product::name() const noexcept { return name_; }

void Product::addMaterial(MaterialId materialId, Quantity perUnit)
{
    if (perUnit < 0)
        throw InvalidArgumentError("Расход сырья не может быть отрицательным");
    spec_[materialId] = perUnit;
}

Quantity Product::materialRequired(MaterialId materialId, Quantity productQty) const
{
    if (productQty < 0)
        throw InvalidArgumentError("Количество изделий не может быть отрицательным");

    auto it = spec_.find(materialId);
    if (it == spec_.end())
        throw NotFoundError("Материала нет в спецификации изделия");

    if (productQty > 0 && it->second > std::numeric_limits<Quantity>::max() / productQty)
        throw InvalidArgumentError("Слишком большая потребность в сырье");
    return it->second * productQty;
}

void Product::addOperation(const Operation& op)
{
    route_.push_back(op);
}

const std::vector<Operation>& Product::route() const noexcept
{
    return route_;
}

}
