#include <iostream>
#include "core/Enterprise.h"
#include "core/Exceptions.h"
#include "core/JsonRepository.h"

#ifdef _WIN32
    #include <windows.h>
#endif

int main(int argc, char* argv[])
{
    #ifdef _WIN32
        SetConsoleOutputCP(CP_UTF8);
    #endif

    try
    {
        pe::Enterprise enterprise;
        if (argc > 1)
            enterprise.load(pe::JsonRepository(argv[1]));
        std::cout << enterprise.statusReport() << '\n';
        return 0;
    }
    catch (const pe::EnterpriseError& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
