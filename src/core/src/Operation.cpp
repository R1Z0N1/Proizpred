#include "core/Operation.h"
#include "core/Exceptions.h"

namespace pe
{

Operation::Operation(OperationId id,
                     std::string name,
                     SimTime durationMin,
                     EquipmentType requiredEquipmentType,
                     Qualification requiredQualification)
    : id_(id),
      name_(std::move(name)),
      durationMin_(durationMin),
      requiredEquipmentType_(requiredEquipmentType),
      requiredQualification_(requiredQualification)
{
    if (durationMin_ <= 0)
        throw InvalidArgumentError("Длительность операции должна быть положительной");
}

OperationId Operation::id() const noexcept { return id_; }
const std::string& Operation::name() const noexcept { return name_; }
SimTime Operation::durationMin() const noexcept { return durationMin_; }
EquipmentType Operation::requiredEquipmentType() const noexcept { return requiredEquipmentType_; }
Qualification Operation::requiredQualification() const noexcept { return requiredQualification_; }

}
