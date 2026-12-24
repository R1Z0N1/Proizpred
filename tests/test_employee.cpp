#include <gtest/gtest.h>
#include "core/Employee.h"
#include "core/Exceptions.h"

TEST(Employee, OccupyFromFree)
{
    pe::Employee e{1, "Иван Иванов", pe::Qualification::Worker};
    e.occupy();
    EXPECT_EQ(e.state(), pe::EmployeeState::Busy);
}

TEST(Employee, CannotOccupyAbsent)
{
    pe::Employee e{1, "Иван Иванов", pe::Qualification::Worker};
    e.markAbsent();
    EXPECT_THROW(e.occupy(), pe::EquipmentUnavailableError);
}

TEST(Employee, ReleaseFromBusy)
{
    pe::Employee e{1, "Иван Иванов", pe::Qualification::Worker};
    e.occupy();
    e.release();
    EXPECT_EQ(e.state(), pe::EmployeeState::Free);
}

TEST(Employee, MarkAbsentFromFree)
{
    pe::Employee e{1, "Иван Иванов", pe::Qualification::Worker};
    e.markAbsent();
    EXPECT_EQ(e.state(), pe::EmployeeState::Absent);
}

TEST(Employee, MarkPresentFromAbsent)
{
    pe::Employee e{1, "Иван Иванов", pe::Qualification::Worker};
    e.markAbsent();
    e.markPresent();
    EXPECT_EQ(e.state(), pe::EmployeeState::Free);
}

TEST(Employee, MarkPresentFromFreeThrows)
{
    pe::Employee e{1, "Иван Иванов", pe::Qualification::Worker};
    EXPECT_THROW(e.markPresent(), pe::EquipmentUnavailableError);
}

TEST(Employee, StateUnchangedAfterFailedOccupy)
{
    pe::Employee e{1, "Иван Иванов", pe::Qualification::Worker};
    e.markAbsent();
    EXPECT_THROW(e.occupy(), pe::EquipmentUnavailableError);
    EXPECT_EQ(e.state(), pe::EmployeeState::Absent);
}
