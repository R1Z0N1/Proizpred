#include "core/Exceptions.h"
#include "core/JsonRepository.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <limits>
#include <string>

namespace
{
    namespace fs = std::filesystem;
    using namespace pe;

    class RepositoryTest : public testing::Test
    {
    protected:
        fs::path dir;
        fs::path file;

        void SetUp() override
        {
            for (int i = 0; i < 1000; ++i)
            {
                auto path = fs::temp_directory_path() / ("pe_repository_" + std::to_string(i));
                if (fs::create_directory(path))
                {
                    dir = path;
                    file = dir / "state.json";
                    return;
                }
            }
            FAIL() << "Cannot create a temporary directory";
        }

        void TearDown() override
        {
            if (!dir.empty())
                fs::remove_all(dir);
        }
    };

    TEST_F(RepositoryTest, SampleRoundTripThroughInterface)
    {
        fs::copy_file(SAMPLE_DATA_PATH, file);
        JsonRepository json(file);
        const IRepository& repo = json;
        const auto sample = repo.load();
        repo.save(sample);
        const auto state = repo.load();
        EXPECT_EQ(state.currentTime, 60);
        ASSERT_EQ(state.orders.size(), 2u);
        const auto& order = state.orders.front();
        EXPECT_EQ(order.id, 1u);
        EXPECT_EQ(order.product, 101u);
        EXPECT_EQ(order.quantity, 25);
        EXPECT_EQ(order.priority, Priority::High);
        EXPECT_EQ(order.status, OrderStatus::InProduction);
        ASSERT_TRUE(order.slot);
        EXPECT_EQ(order.slot->start, 30);
        EXPECT_EQ(order.slot->finish, 90);
        EXPECT_EQ(state.orders.back().earliestStart, 120);
        EXPECT_FALSE(state.orders.back().slot);
    }

    TEST_F(RepositoryTest, CreatesAndReplacesFile)
    {
        JsonRepository repo(file);
        const auto max = std::numeric_limits<Quantity>::max();
        repo.save({max, {{1, 2, max, Priority::Urgent, OrderStatus::New}}});
        const auto loaded = repo.load();
        EXPECT_EQ(loaded.currentTime, max);
        ASSERT_EQ(loaded.orders.size(), 1u);
        EXPECT_EQ(loaded.orders.front().quantity, max);
        repo.save({});
        EXPECT_TRUE(repo.load().orders.empty());
    }

    TEST_F(RepositoryTest, MissingFileAndMissingParent)
    {
        EXPECT_THROW(JsonRepository(file).load(), StorageError);
        EXPECT_THROW(JsonRepository(file / "missing.json").save({}), StorageError);
        EXPECT_FALSE(fs::exists(file));
    }

    TEST_F(RepositoryTest, RejectsDamagedOrIncompleteFile)
    {
        for (const auto* contents : {"", "{", "{}", "null",
             R"({"version":1,"currentTime":0,"orders":[]} garbage)",
             R"({"version":2,"currentTime":0,"orders":[]})",
             R"({"version":1,"currentTime":0,"orders":{}})",
             R"({"version":1,"currentTime":0,"orders":[{}]})",
             R"({"version":1,"currentTime":-1,"orders":[]})",
             R"({"version":1,"currentTime":9223372036854775808,"orders":[]})"})
        {
            SCOPED_TRACE(contents);
            std::ofstream(file) << contents;
            EXPECT_THROW(JsonRepository(file).load(), StorageError);
        }
    }

    TEST_F(RepositoryTest, RejectsInvalidOrderFields)
    {
        const std::string prefix = R"({"version":1,"currentTime":0,"orders":[{)";
        const std::string suffix = R"(,"product":2,"status":"New","earliestStart":0,"slot":null}]})";
        for (const auto* fields : {
            R"("id":4294967296,"quantity":1,"priority":"Low")",
            R"("id":1,"quantity":1.5,"priority":"Low")",
            R"("id":1,"quantity":0,"priority":"Low")",
            R"("id":1,"quantity":1,"priority":"Bad")"})
        {
            SCOPED_TRACE(fields);
            std::ofstream(file) << prefix << fields << suffix;
            EXPECT_THROW(JsonRepository(file).load(), StorageError);
        }
    }

    TEST_F(RepositoryTest, FailedSavePreservesPreviousState)
    {
        JsonRepository repo(file);
        repo.save({42, {}});
        OrderSnapshot order{1, 2, 5, Priority::Normal, OrderStatus::New};
        EXPECT_THROW(repo.save({0, {order, order}}), StorageError);
        order.status = OrderStatus::Planned;
        EXPECT_THROW(repo.save({0, {order}}), StorageError);
        order.slot = SlotSnapshot{20, 10};
        EXPECT_THROW(repo.save({0, {order}}), StorageError);
        const auto busy = dir / "state.json.tmp";
        fs::create_directory(busy);
        EXPECT_THROW(repo.save({}), StorageError);
        EXPECT_TRUE(fs::exists(busy));
        EXPECT_EQ(repo.load().currentTime, 42);
    }

    TEST_F(RepositoryTest, FailedRenameCleansUp)
    {
        fs::create_directory(file);
        EXPECT_THROW(JsonRepository(file).save({}), StorageError);
        EXPECT_TRUE(fs::is_directory(file));
        EXPECT_FALSE(fs::exists(dir / "state.json.tmp"));
    }
}
