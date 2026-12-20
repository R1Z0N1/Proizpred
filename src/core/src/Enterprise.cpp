#include "core/Enterprise.h"
#include "core/Exceptions.h"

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

    void Enterprise::advance(SimTime until)
    {
        if (until < currentTime_)
        {
            throw InvalidArgumentError("Заданное время меньше текущего");
        }

        currentTime_ = until;
    }
}