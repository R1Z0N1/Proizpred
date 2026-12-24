#include <gtest/gtest.h>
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
