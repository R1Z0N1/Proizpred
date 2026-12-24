#include <gtest/gtest.h>
#include "core/Equipment.h"
#include "core/Exceptions.h"

TEST(Equipment, OccupyFromIdle)
{
    pe::Equipment eq{1, pe::EquipmentType::Lathe};
    eq.occupy();
    EXPECT_EQ(eq.state(), pe::EquipmentState::Busy);
}

TEST(Equipment, CannotOccupyBroken)
{
    pe::Equipment eq{1, pe::EquipmentType::Lathe};
    eq.breakDown();
    EXPECT_THROW(eq.occupy(), pe::EquipmentUnavailableError);
}

TEST(Equipment, CannotOccupyBusy)
{
    pe::Equipment eq{1, pe::EquipmentType::Lathe};
    eq.occupy();
    EXPECT_THROW(eq.occupy(), pe::EquipmentUnavailableError);
}

TEST(Equipment, ReleaseFromBusy)
{
    pe::Equipment eq{1, pe::EquipmentType::Lathe};
    eq.occupy();
    eq.release();
    EXPECT_EQ(eq.state(), pe::EquipmentState::Idle);
}

TEST(Equipment, ReleaseFromIdleThrows)
{
    pe::Equipment eq{1, pe::EquipmentType::Lathe};
    EXPECT_THROW(eq.release(), pe::EquipmentUnavailableError);
}

TEST(Equipment, BreakDownFromIdle)
{
    pe::Equipment eq{1, pe::EquipmentType::Lathe};
    eq.breakDown();
    EXPECT_EQ(eq.state(), pe::EquipmentState::Broken);
}

TEST(Equipment, RepairFromBroken)
{
    pe::Equipment eq{1, pe::EquipmentType::Lathe};
    eq.breakDown();
    eq.repair();
    EXPECT_EQ(eq.state(), pe::EquipmentState::Idle);
}

TEST(Equipment, RepairFromIdleThrows)
{
    pe::Equipment eq{1, pe::EquipmentType::Lathe};
    EXPECT_THROW(eq.repair(), pe::EquipmentUnavailableError);
}

TEST(Equipment, StateUnchangedAfterFailedOccupy)
{
    pe::Equipment eq{1, pe::EquipmentType::Lathe};
    eq.breakDown();
    EXPECT_THROW(eq.occupy(), pe::EquipmentUnavailableError);
    EXPECT_EQ(eq.state(), pe::EquipmentState::Broken);
}
