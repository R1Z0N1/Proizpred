#include "core/Exceptions.h"
#include "core/Material.h"
#include "core/Warehouse.h"

#include <gtest/gtest.h>

TEST(WarehouseIntegrationTest, StockReserveReleaseConsumeAndProducts) {
    using namespace pe;

    Warehouse wh;
    Material steel{1, "Steel", "kg", 100};
    wh.addMaterial(steel);

    EXPECT_EQ(wh.availableMaterial(1), 100);

    wh.addMaterialStock(1, 50);
    EXPECT_EQ(wh.availableMaterial(1), 150);

    wh.reserveMaterial(1, 10, 40);
    EXPECT_EQ(wh.availableMaterial(1), 110);

    EXPECT_THROW(wh.reserveMaterial(1, 11, 500), NotEnoughMaterialError);
    EXPECT_THROW(wh.addMaterialStock(999, 10), NotFoundError);
    EXPECT_THROW(wh.addMaterialStock(1, 0), StorageError);
    EXPECT_THROW(wh.addMaterialStock(1, -5), StorageError);

    wh.releaseMaterialReservation(1, 10, 10);
    EXPECT_EQ(wh.availableMaterial(1), 120);

    wh.consumeReservedMaterial(1, 10, 30);
    EXPECT_EQ(wh.availableMaterial(1), 120);

    EXPECT_THROW(wh.consumeReservedMaterial(1, 10, 999), NotEnoughMaterialError);

    wh.receiveProduct(7, 25);
    EXPECT_EQ(wh.productStock(7), 25);
    wh.shipProduct(7, 10);
    EXPECT_EQ(wh.productStock(7), 15);
    EXPECT_THROW(wh.shipProduct(7, 50), NotEnoughMaterialError);
    EXPECT_THROW(wh.shipProduct(888, 1), NotFoundError);
}
