#include "ConsoleUi.h"
#include "core/Enterprise.h"
#include <iostream>
#include <filesystem>

#ifdef _WIN32
#include <windows.h>
#endif

namespace
{
    int start(const std::filesystem::path& executable, const std::filesystem::path& file)
    {
        pe::Enterprise enterprise;
        pe::ConsoleUi ui(enterprise, std::cin, std::cout);
        const auto example = executable.parent_path() / "acceptance.json";
        ui.run(file.u8string(), example.u8string());
        return 0;
    }
}

#ifdef _WIN32
int wmain(int argc, wchar_t* argv[])
{
    const auto input = GetConsoleCP();
    const auto output = GetConsoleOutputCP();
    SetConsoleCP(CP_UTF8);
    SetConsoleOutputCP(CP_UTF8);
    const int result = start(argv[0], argc > 1 ? argv[1] : L"");
    if (input) SetConsoleCP(input);
    if (output) SetConsoleOutputCP(output);
    return result;
}
#else
int main(int argc, char* argv[])
{
    return start(argv[0], argc > 1 ? argv[1] : "");
}
#endif
