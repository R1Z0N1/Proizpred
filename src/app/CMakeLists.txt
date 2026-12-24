add_library(console_ui STATIC ConsoleUi.cpp)
target_include_directories(console_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(console_ui PUBLIC core PRIVATE storage)

add_executable(app main.cpp)
target_link_libraries(app PRIVATE console_ui)
if (MINGW)
    target_link_options(app PRIVATE -municode)
endif()

# Пример доступен рядом с приложением независимо от рабочей папки.
add_custom_command(TARGET app POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${PROJECT_SOURCE_DIR}/data/acceptance.json"
            "$<TARGET_FILE_DIR:app>/acceptance.json"
    VERBATIM)
