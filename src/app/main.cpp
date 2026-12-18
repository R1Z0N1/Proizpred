#include <iostream>
#include "core/Enterprise.h"

#ifdef _WIN32
    #include <windows.h>
#endif

int main()
{
    #ifdef _WIN32
        SetConsoleOutputCP(CP_UTF8);
    #endif

    pe::Enterprise enterprise;
    std::cout << enterprise.statusReport() << "\n";

    return 0;
}