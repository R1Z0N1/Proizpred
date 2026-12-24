#pragma once

#include "core/Types.h"

namespace pe
{
    struct QualityResult
    {
        Quantity defective; // Выявлено при контроле.
        Quantity accepted;  // К приёмке на склад.
        Quantity scrapped;  // К списанию, включая всю отклонённую партию.

        // Отклонённую партию отгружать нельзя.
        bool rejected() const noexcept { return accepted == 0; }
    };

    class QualityControl
    {
    public:
        // До 2% включительно списываем дефекты, выше порога — всю партию.
        static QualityResult inspect(Quantity produced, Quantity defective);
    };
}
