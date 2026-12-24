#include "core/Product.h"
#include "core/Exceptions.h"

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
        throw InvalidArgumentError("Material per unit must be non-negative");
    spec_[materialId] = perUnit;
}

Quantity Product::materialRequired(MaterialId materialId, Quantity productQty) const
{
    if (productQty < 0)
        throw InvalidArgumentError("Product quantity must be non-negative");

    auto it = spec_.find(materialId);
    if (it == spec_.end())
        throw NotFoundError("Material not found in product specification");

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
