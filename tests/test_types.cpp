#include <gtest/gtest.h>
#include <string_view>
#include "core/Types.h"

TEST(Types,ToStringNewStatus)
{
    EXPECT_EQ(std::string_view("New"),pe::toString(pe::OrderStatus::New));
}

TEST(Types,ToStringPlannedStatus)
{
    EXPECT_EQ(std::string_view("Planned"),pe::toString(pe::OrderStatus::Planned));
}

TEST(Types,ToStringInProductionStatus)
{
    EXPECT_EQ(std::string_view("InProduction"),pe::toString(pe::OrderStatus::InProduction));
}

TEST(Types,ToStringQualityCheckStatus)
{
    EXPECT_EQ(std::string_view("QualityCheck"),pe::toString(pe::OrderStatus::QualityCheck));
}

TEST(Types,ToStringInStockStatus)
{
    EXPECT_EQ(std::string_view("InStock"),pe::toString(pe::OrderStatus::InStock));
}

TEST(Types,ToStringShippedStatus)
{
    EXPECT_EQ(std::string_view("Shipped"),pe::toString(pe::OrderStatus::Shipped));
}

TEST(Types,ToStringCancelledStatus)
{
    EXPECT_EQ(std::string_view("Cancelled"),pe::toString(pe::OrderStatus::Cancelled));
}