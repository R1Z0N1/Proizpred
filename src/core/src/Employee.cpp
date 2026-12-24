#include "core/Employee.h"
#include "core/Exceptions.h"

namespace pe
{

Employee::Employee(EmployeeId id, std::string fio, Qualification qualification)
    : id_(id), fio_(std::move(fio)), qualification_(qualification),
      state_(EmployeeState::Free)
{
}

EmployeeId Employee::id() const noexcept { return id_; }
const std::string& Employee::fio() const noexcept { return fio_; }
Qualification Employee::qualification() const noexcept { return qualification_; }
EmployeeState Employee::state() const noexcept { return state_; }

void Employee::occupy()
{
    if (state_ != EmployeeState::Free)
        throw EquipmentUnavailableError("Employee is not free");
    state_ = EmployeeState::Busy;
}

void Employee::release()
{
    if (state_ != EmployeeState::Busy)
        throw EquipmentUnavailableError("Employee is not busy");
    state_ = EmployeeState::Free;
}

void Employee::markAbsent()
{
    if (state_ == EmployeeState::Absent)
        return;
    state_ = EmployeeState::Absent;
}

void Employee::markPresent()
{
    if (state_ != EmployeeState::Absent)
        throw EquipmentUnavailableError("Employee is not absent");
    state_ = EmployeeState::Free;
}

}
