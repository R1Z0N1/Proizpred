#pragma once

#include "core/IRepository.h"

#include <filesystem>

namespace pe
{
    class JsonRepository final : public IRepository
    {
    public:
        // Файл открывается только при вызове save или load.
        explicit JsonRepository(std::filesystem::path file);

        // Заменяет предыдущий файл после успешной записи нового.
        void save(const EnterpriseSnapshot& state) const override;

        // Читает JSON и проверяет версию формата и поля снимка.
        EnterpriseSnapshot load() const override;

    private:
        std::filesystem::path file_;
    };
}
