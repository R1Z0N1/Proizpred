file(GLOB_RECURSE CODE_SOURCES CONFIGURE_DEPENDS src/*.cpp)

add_library(core STATIC ${CODE_SOURCES})
target_include_directories(core PUBLIC include)