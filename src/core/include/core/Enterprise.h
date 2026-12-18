#pragma once
#include <string>

namespace pe
{
    class Enterprise{
        public:
            Enterprise()=default;

            std::string statusReport() const;
    };
}