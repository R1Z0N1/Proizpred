#include <gtest/gtest.h>
#include <limits>
#include "core/Product.h"
#include "core/Exceptions.h"

TEST(Product, MaterialRequiredCalculation)
{
    pe::Product p{1, "Болт"};
    p.addMaterial(100, 3);
    EXPECT_EQ(p.materialRequired(100, 10), 30);
}

TEST(Product, MaterialRequiredUnknownThrows)
{
    pe::Product p{1, "Болт"};
    EXPECT_THROW(p.materialRequired(999, 1), pe::NotFoundError);
}

TEST(Product, RouteOrderPreserved)
{
    pe::Product p{1, "Болт"};

    pe::Operation op1{1, "Точить", 10, pe::EquipmentType::Lathe, pe::Qualification::Worker};
    pe::Operation op2{2, "Фрезеровать", 20, pe::EquipmentType::Mill, pe::Qualification::Worker};
    pe::Operation op3{3, "Покрасить", 5, pe::EquipmentType::Press, pe::Qualification::Master};

    p.addOperation(op1);
    p.addOperation(op2);
    p.addOperation(op3);

    const auto& route = p.route();
    ASSERT_EQ(route.size(), 3u);
    EXPECT_EQ(route[0].id(), 1u);
    EXPECT_EQ(route[1].id(), 2u);
    EXPECT_EQ(route[2].id(), 3u);
}

TEST(Product, AddMaterialUpdatesSpec)
{
    pe::Product p{1, "Болт"};
    p.addMaterial(100, 3);
    p.addMaterial(100, 5);
    EXPECT_EQ(p.materialRequired(100, 1), 5);
}

TEST(Product, NegativePerUnitThrows)
{
    pe::Product p{1, "Болт"};
    EXPECT_THROW(p.addMaterial(100, -1), pe::InvalidArgumentError);
}

TEST(Product, EarliestFinishIncludesStartAndEveryStep)
{
    pe::Product item(101, "Втулка");
    EXPECT_THROW(item.earliestFinish(1, 0), pe::InvalidArgumentError);
    item.addOperation({1, "Точение", 2, pe::EquipmentType::Lathe, pe::Qualification::Worker});
    item.addOperation({2, "Фрезерование", 1, pe::EquipmentType::Mill, pe::Qualification::Master});
    EXPECT_EQ(item.earliestFinish(100, 40), 340);
    EXPECT_THROW(item.earliestFinish(0, 0), pe::InvalidArgumentError);
    const auto limit = std::numeric_limits<pe::SimTime>::max();
    EXPECT_EQ(item.earliestFinish(1, limit - 3), limit);
    EXPECT_THROW(item.earliestFinish(1, limit - 2), pe::InvalidArgumentError);
    EXPECT_THROW(item.earliestFinish(limit, 0), pe::InvalidArgumentError);
}
