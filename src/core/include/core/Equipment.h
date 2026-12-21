#pragma once

#include "core/Types.h"

namespace pe
{
class Equipment
{
public:
    Equipment(EquipmentId id, EquipmentType type);

    EquipmentId id() const noexcept;
    EquipmentType type() const noexcept;
    EquipmentState state() const noexcept;

    void occupy();

    void release();

    void breakDown();

    void repair();

private:
    EquipmentId id_;
    EquipmentType type_;
    EquipmentState state_ = EquipmentState::Idle;
};

}
