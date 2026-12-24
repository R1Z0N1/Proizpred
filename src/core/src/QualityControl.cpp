#include "core/QualityControl.h"
#include "core/Exceptions.h"

namespace pe
{
    QualityResult QualityControl::inspect(Quantity produced, Quantity defective)
    {
        if (produced <= 0 || defective < 0 || defective > produced)
            throw InvalidArgumentError("Недопустимый размер партии или количество брака");

        // 2/100 = 1/50. Деление исключает переполнение и округление процента.
        const auto scrapped = defective <= produced / 50 ? defective : produced;
        return {defective, produced - scrapped, scrapped};
    }
}
