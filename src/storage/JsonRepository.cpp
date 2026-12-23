#include "core/JsonRepository.h"
#include "core/Exceptions.h"

#include <nlohmann/json.hpp>

#include <fstream>
#include <initializer_list>
#include <limits>
#include <set>
#include <string>
#include <utility>

namespace pe
{
    namespace
    {
        namespace fs = std::filesystem;
        using Json = nlohmann::json;
        constexpr int version = 1;

        template<class T>
        T number(const Json& object, const char* key)
        {
            const auto& value = object.at(key);
            // get<T>() сам по себе допускает усечение и переполнение.
            if (!value.is_number_integer() ||
                (!value.is_number_unsigned() && value.get<std::int64_t>() < 0) ||
                value.get<std::uint64_t>() > std::uint64_t(std::numeric_limits<T>::max()))
                throw StorageError(std::string("Недопустимое число в поле ") + key);
            return value.get<T>();
        }

        template<class T>
        T readEnum(const Json& value, std::initializer_list<T> variants)
        {
            const auto& name = value.get_ref<const std::string&>();
            for (auto variant : variants)
                if (toString(variant) == name)
                    return variant;
            throw StorageError("Неизвестное значение перечисления: " + name);
        }

        void validate(const EnterpriseSnapshot& state)
        {
            if (state.currentTime < 0)
                throw StorageError("Отрицательное время предприятия");

            std::set<OrderId> ids;
            for (const auto& order : state.orders)
            {
                if (!ids.insert(order.id).second)
                    throw StorageError("Повторяется номер заказа");
                if (order.quantity <= 0 || order.earliestStart < 0 ||
                    toString(order.priority) == "Unknown" || toString(order.status) == "Unknown")
                    throw StorageError("Некорректные данные заказа");
                if (order.slot && (order.slot->start < order.earliestStart ||
                                   order.slot->finish <= order.slot->start))
                    throw StorageError("Некорректный интервал производства");
                if ((order.status == OrderStatus::Planned || order.status == OrderStatus::InProduction)
                    && !order.slot)
                    throw StorageError("Нет интервала производства");
            }
        }

        EnterpriseSnapshot decode(const Json& root)
        {
            if (number<int>(root, "version") != version)
                throw StorageError("Неподдерживаемая версия файла");
            EnterpriseSnapshot state;
            state.currentTime = number<SimTime>(root, "currentTime");
            for (const auto& item : root.at("orders").get_ref<const Json::array_t&>())
            {
                OrderSnapshot order{};
                order.id = number<OrderId>(item, "id");
                order.product = number<ProductId>(item, "product");
                order.quantity = number<Quantity>(item, "quantity");
                order.priority = readEnum(item.at("priority"), {
                    Priority::Low, Priority::Normal, Priority::High, Priority::Urgent});
                order.status = readEnum(item.at("status"), {
                    OrderStatus::New, OrderStatus::Planned, OrderStatus::InProduction,
                    OrderStatus::QualityCheck, OrderStatus::InStock, OrderStatus::Shipped,
                    OrderStatus::Cancelled});
                order.earliestStart = number<SimTime>(item, "earliestStart");
                const auto& slot = item.at("slot");
                if (!slot.is_null())
                    order.slot = SlotSnapshot{number<SimTime>(slot, "start"), number<SimTime>(slot, "finish")};
                state.orders.push_back(order);
            }
            validate(state);
            return state;
        }

        Json encode(const EnterpriseSnapshot& state)
        {
            validate(state);
            Json orders = Json::array();
            for (const auto& order : state.orders)
            {
                Json slot = nullptr;
                if (order.slot)
                    slot = {{"start", order.slot->start}, {"finish", order.slot->finish}};
                orders.push_back({
                    {"id", order.id}, {"product", order.product}, {"quantity", order.quantity},
                    {"priority", toString(order.priority)}, {"status", toString(order.status)},
                    {"earliestStart", order.earliestStart}, {"slot", slot}
                });
            }
            return {{"version", version}, {"currentTime", state.currentTime}, {"orders", orders}};
        }

        // Отдельная папка рядом с файлом исключает перезапись чужого временного файла.
        void replaceFile(const fs::path& file, const std::string& contents)
        {
            auto dir = file;
            dir += ".tmp";
            const auto temp = dir / "snapshot.json";
            if (!fs::create_directory(dir))
                throw StorageError("Временная папка занята");
            try
            {
                std::ofstream output;
                output.exceptions(std::ios::failbit | std::ios::badbit);
                output.open(temp, std::ios::binary);
                output << contents << '\n';
                output.close();
                fs::rename(temp, file);
            }
            catch (...)
            {
                std::error_code ignored;
                fs::remove(temp, ignored);
                fs::remove(dir, ignored);
                throw;
            }
            std::error_code ignored;
            fs::remove(dir, ignored);
        }
    }

    JsonRepository::JsonRepository(std::filesystem::path file) : file_(std::move(file))
    {
    }

    void JsonRepository::save(const EnterpriseSnapshot& state) const
    {
        try
        {
            replaceFile(file_, encode(state).dump(2));
        }
        catch (const std::system_error& error)
        {
            throw StorageError(std::string("Ошибка записи: ") + error.what());
        }
    }

    EnterpriseSnapshot JsonRepository::load() const
    {
        try
        {
            if (!fs::is_regular_file(file_))
                throw StorageError("Файл состояния не найден");
            std::ifstream input(file_, std::ios::binary);
            if (!input)
                throw StorageError("Не удалось открыть файл состояния");
            input.exceptions(std::ios::badbit);
            return decode(Json::parse(input));
        }
        catch (const Json::exception& error)
        {
            throw StorageError(std::string("Ошибка JSON: ") + error.what());
        }
        catch (const std::system_error& error)
        {
            throw StorageError(std::string("Ошибка чтения: ") + error.what());
        }
    }
}
