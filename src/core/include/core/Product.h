#pragma once

#include "core/Types.h"
#include "core/Operation.h"

#include <map>
#include <string>
#include <vector>

namespace pe
{
class Product
{
public:
    Product(ProductId id, std::string name);

    ProductId id() const noexcept;
    const std::string& name() const noexcept;

    // Нормы расхода на единицу изделия.
    const auto& specification() const noexcept { return spec_; }

    void addMaterial(MaterialId materialId, Quantity perUnit);

    Quantity materialRequired(MaterialId materialId, Quantity productQty) const;

    // Полный комплект сырья для партии с проверкой диапазона количеств.
    std::map<MaterialId, Quantity> batchMaterials(Quantity quantity) const;

    // Самая ранняя готовность всей партии без очереди и простоев.
    SimTime earliestFinish(Quantity quantity, SimTime start) const;

    void addOperation(const Operation& op);

    const std::vector<Operation>& route() const noexcept;

private:
    ProductId id_;
    std::string name_;
    std::map<MaterialId, Quantity> spec_;
    std::vector<Operation> route_;
};

}
