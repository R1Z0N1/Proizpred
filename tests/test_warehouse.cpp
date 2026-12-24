#include "core/Exceptions.h"
#include "core/Product.h"
#include "core/Warehouse.h"
#include <gtest/gtest.h>
#include <limits>

TEST(Warehouse, DuplicateMaterialCannotReplaceReservedStock)
{
    pe::Warehouse wh;
    wh.addMaterial(pe::Material(10, "Сталь", "г", 100));
    wh.reserveMaterial(10, 1, 50);
    EXPECT_THROW(wh.addMaterial(pe::Material(10, "Медь", "кг", 1)), pe::StorageError);
    EXPECT_EQ(50, wh.availableMaterial(10));
    EXPECT_EQ(50, wh.materials().at(10).reservedFor(1));
    EXPECT_EQ("Сталь", wh.materials().at(10).name());
}

TEST(Warehouse, OverflowNeverChangesStockOrReservations)
{
    const auto max = std::numeric_limits<pe::Quantity>::max();
    pe::Warehouse wh;
    wh.addMaterial(pe::Material(10, "Сталь", "г", max));
    wh.reserveMaterial(10, 1, 50);
    EXPECT_THROW(wh.addMaterialStock(10, 1), pe::StorageError);
    EXPECT_EQ(max - 50, wh.availableMaterial(10));
    EXPECT_EQ(50, wh.materials().at(10).reservedFor(1));
    wh.receiveProduct(101, max);
    EXPECT_THROW(wh.receiveProduct(101, 1), pe::StorageError);
    EXPECT_EQ(max, wh.productStock(101));
}

TEST(Warehouse, InvalidReservationDoesNotAffectOtherOrders)
{
    pe::Warehouse wh;
    wh.addMaterial(pe::Material(1, "Сталь", "г", 100));
    wh.reserveMaterial(1, 1, 60);
    wh.reserveMaterial(1, 2, 40);
    EXPECT_THROW(wh.consumeReservedMaterial(1, 2, 41), pe::NotEnoughMaterialError);
    EXPECT_THROW(wh.releaseMaterialReservation(1, 1, 61), pe::StorageError);
    EXPECT_EQ(0, wh.availableMaterial(1));
    wh.releaseMaterialReservation(1, 2, 40);
    wh.consumeReservedMaterial(1, 1, 60);
    EXPECT_EQ(40, wh.materials().at(1).total());
    EXPECT_EQ(40, wh.availableMaterial(1));
}

TEST(Product, RejectsOverflowInSpecification)
{
    pe::Product item(1, "Гайка");
    item.addMaterial(10, 2);
    const auto max = std::numeric_limits<pe::Quantity>::max();
    EXPECT_EQ(max - 1, item.materialRequired(10, max / 2));
    EXPECT_THROW(item.materialRequired(10, max / 2 + 1), pe::InvalidArgumentError);
}
