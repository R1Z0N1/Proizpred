#include "core/Enterprise.h"

namespace pe
{
    std::string Enterprise::statusReport() const
    {
        return "Предприятие: данных пока нет";
    }

    SimTime Enterprise::currentTime() const
    {
        return currentTime_;
    }
}