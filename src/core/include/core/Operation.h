#pragma once

#include "core/Types.h"

#include <string>

namespace pe
{
class Operation 
{
public:
    Operation(OperationId id,
              std::string name,
              SimTime durationMin,
              EquipmentType requiredEquipmentType,
              Qualification requiredQualification);

    OperationId id() const noexcept;
    const std::string& name() const noexcept;
    SimTime durationMin() const noexcept;
    EquipmentType requiredEquipmentType() const noexcept;
    Qualification requiredQualification() const noexcept;

private:
    OperationId id_;
    std::string name_;
    SimTime durationMin_;
    EquipmentType requiredEquipmentType_;
    Qualification requiredQualification_;
};

}
