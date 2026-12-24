#include <gtest/gtest.h>
#include <core/Exceptions.h>

TEST(Exceptions,NotFoundErrorIsCatchableAsEnterpriseError)
{
    try
    {
        throw pe::NotFoundError("Нет такого заказа");
    }

    catch (const pe:: EnterpriseError& e)
    {
        EXPECT_STREQ("Нет такого заказа", e.what());
    }
}

TEST(Exceptions,NotEnoughMaterialErrorIsCatchableAsEnterpriseError)
{
    try
    {
        throw pe::NotEnoughMaterialError("Недостаточно материала");
    }

    catch (const pe:: EnterpriseError& e)
    {
        EXPECT_STREQ("Недостаточно материала", e.what());
    }
}

TEST(Exceptions,EquipmentUnavailableErrorIsCatchableAsEnterpriseError)
{
    try
    {
        throw pe::EquipmentUnavailableError("Оборудование недоступно");
    }

    catch (const pe:: EnterpriseError& e)
    {
        EXPECT_STREQ("Оборудование недоступно", e.what());
    }
}

TEST(Exceptions,InvalidOrderStateErrorIsCatchableAsEnterpriseError)
{
    try
    {
        throw pe::InvalidOrderStateError("Неверный статус заказа");
    }

    catch (const pe:: EnterpriseError& e)
    {
        EXPECT_STREQ("Неверный статус заказа", e.what());
    }
}

TEST(Exceptions,StorageErrorIsCatchableAsEnterpriseError)
{
    try
    {
        throw pe::StorageError("Ошибка хранения");
    }

    catch (const pe:: EnterpriseError& e)
    {
        EXPECT_STREQ("Ошибка хранения", e.what());
    }
}

TEST(Exceptions,InvalidArgumentErrorIsCatchableAsEnterpriseError)
{
    try
    {
        throw pe::InvalidArgumentError("Неверный аргумент");
    }

    catch (const pe:: EnterpriseError& e)
    {
        EXPECT_STREQ("Неверный аргумент", e.what());
    }
}