include(FetchContent) 
FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)  # нужно для MSVC
FetchContent_MakeAvailable(googletest)

include(GoogleTest)

add_executable(core_tests test_smoke.cpp)
target_link_libraries(core_tests PRIVATE core GTest::gtest_main)
gtest_discover_tests(core_tests)