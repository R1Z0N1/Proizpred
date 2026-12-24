#include "core/Equipment.h"
#include "core/Exceptions.h"

namespace pe
{

Equipment::Equipment(EquipmentId id, EquipmentType type)
    : id_(id), type_(type), state_(EquipmentState::Idle)
{
}

EquipmentId Equipment::id() const noexcept { return id_; }
EquipmentType Equipment::type() const noexcept { return type_; }
EquipmentState Equipment::state() const noexcept { return state_; }

void Equipment::occupy()
{
    if (state_ != EquipmentState::Idle)
        throw EquipmentUnavailableError("Станок уже занят или сломан");
    state_ = EquipmentState::Busy;
}

void Equipment::release()
{
    if (state_ != EquipmentState::Busy)
        throw EquipmentUnavailableError("У станка нет активного простоя");
    state_ = EquipmentState::Idle;
}

void Equipment::breakDown()
{
    if (state_ == EquipmentState::Broken)
        return;
    state_ = EquipmentState::Broken;
}

void Equipment::repair()
{
    if (state_ != EquipmentState::Broken)
        throw EquipmentUnavailableError("Станок исправен");
    state_ = EquipmentState::Idle;
}

}
