include(FetchContent) 
FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)  # нужно для MSVC
FetchContent_MakeAvailable(googletest)

include(GoogleTest)

file(GLOB TEST_SOURCES CONFIGURE_DEPENDS test_*.cpp)
add_executable(core_tests ${TEST_SOURCES})
target_link_libraries(core_tests PRIVATE core storage console_ui GTest::gtest_main)
target_compile_definitions(core_tests PRIVATE SAMPLE_DATA_PATH="${PROJECT_SOURCE_DIR}/data/sample_data.json")
gtest_discover_tests(core_tests)
