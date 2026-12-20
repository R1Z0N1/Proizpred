#pragma once

#include "core/Types.h"

#include <string>

namespace pe
{
class Employee
{
public:
    Employee(EmployeeId id, std::string fio, Qualification qualification);

    EmployeeId id() const noexcept;
    const std::string& fio() const noexcept;
    Qualification qualification() const noexcept;
    EmployeeState state() const noexcept;

    void occupy();

    void release();

    void markAbsent();

    void markPresent();

private:
    EmployeeId id_;
    std::string fio_;
    Qualification qualification_;
    EmployeeState state_ = EmployeeState::Free;
};

}
