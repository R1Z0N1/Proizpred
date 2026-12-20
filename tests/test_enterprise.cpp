#include <gtest/gtest.h>
#include <core/Enterprise.h>
#include <core/Exceptions.h>

TEST(Enterprise, AdvanceTimeChange)
{
    pe::Enterprise enterprise;
    pe::SimTime initialTime = enterprise.currentTime();
    pe::SimTime newTime = initialTime + 10;

    enterprise.advance(newTime);

    EXPECT_EQ(enterprise.currentTime(), newTime);
}

TEST(Enterprise, AdvanceTimeInvalid)
{
    pe::Enterprise enterprise;
    pe::SimTime initialTime = enterprise.currentTime();
    pe::SimTime invalidTime = initialTime - 10;

    EXPECT_THROW(enterprise.advance(invalidTime), pe::InvalidArgumentError);
    EXPECT_EQ(enterprise.currentTime(), initialTime);
}