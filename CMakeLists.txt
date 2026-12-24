cmake_minimum_required(VERSION 3.16)
project(Proizpred VERSION 0.1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if (MSVC)
    add_compile_options(/W4 /utf-8)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# У локализованного MSVC CMake иногда перекодирует префикс /showIncludes.
# Ninja должен получить те же байты, иначе изменения заголовков игнорируются.
if(MSVC AND CMAKE_GENERATOR MATCHES "Ninja" AND CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    set(probe_dir "${CMAKE_CURRENT_BINARY_DIR}/CMakeFiles/includes-probe")
    file(MAKE_DIRECTORY "${probe_dir}")
    file(WRITE "${probe_dir}/probe.h" "")
    file(WRITE "${probe_dir}/probe.cpp" "#include \"probe.h\"\n")
    execute_process(COMMAND "${CMAKE_CXX_COMPILER}" /nologo /showIncludes /Zs probe.cpp
        WORKING_DIRECTORY "${probe_dir}" ENCODING NONE
        OUTPUT_VARIABLE includes ERROR_VARIABLE includes RESULT_VARIABLE probe_result)
    if(probe_result EQUAL 0 AND includes MATCHES "([^\r\n]+: +)[A-Za-z]:[^\r\n]*probe[.]h")
        set(CMAKE_CL_SHOWINCLUDES_PREFIX "${CMAKE_MATCH_1}")
    endif()
endif()

add_subdirectory(src/core)
add_subdirectory(src/storage)
add_subdirectory(src/app)

enable_testing()
add_subdirectory(tests)
