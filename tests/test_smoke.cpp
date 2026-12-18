#include <gtest/gtest.h>
#include "core/Enterprise.h"
#include "core/Exceptions.h"

TEST(Smoke,StatusReportIsNotEmpty)
{
    pe::Enterprise e;
    EXPECT_FALSE(e.statusReport().empty());
}

TEST(Smoke,SpecificErrorIsCatchableAsBase)
{
    EXPECT_THROW(throw pe::NotFoundError("Нет заказа"), pe::EnterpriseError);
}