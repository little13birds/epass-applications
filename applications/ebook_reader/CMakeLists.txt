set(APPLICATION_NAME ebook_reader)

# The temp delivery ships a non-parsing preview backend so the UI can be
# compiled in isolation. Flip this OFF only after the crengine-ng C++ adapter
# (src/engine/engine_crengine.cpp) has been supplied by the integration round.
option(EBOOK_USE_MOCK_ENGINE "Use the in-memory UI preview engine" ON)

find_package(Threads REQUIRED)

set(EBOOK_SOURCES
    src/main.c
    src/port/platform.c
    src/state.c
    src/ui/ui.c
)
if(EBOOK_USE_MOCK_ENGINE)
    list(APPEND EBOOK_SOURCES src/engine/engine_mock.c)
else()
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/engine/engine_crengine.cpp")
        message(FATAL_ERROR
            "engine_crengine.cpp is not part of this UI delivery; keep "
            "EBOOK_USE_MOCK_ENGINE=ON for preview or add the crengine-ng C++ adapter")
    endif()
    list(APPEND EBOOK_SOURCES src/engine/engine_crengine.cpp)
endif()

add_executable(${APPLICATION_NAME} ${EBOOK_SOURCES})
set_target_properties(${APPLICATION_NAME} PROPERTIES OUTPUT_NAME "ebook_reader-v2")

target_include_directories(${APPLICATION_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/engine
    ${CMAKE_CURRENT_SOURCE_DIR}/src/ui
    ${CMAKE_CURRENT_SOURCE_DIR}/src/port
    ${LIBDRM_INCLUDE_DIRS}
    ${FREETYPE_INCLUDE_DIRS}
)

target_compile_definitions(${APPLICATION_NAME} PRIVATE _FILE_OFFSET_BITS=64)
target_compile_options(${APPLICATION_NAME} PRIVATE -Wall -Wextra -Wpedantic)

target_link_libraries(${APPLICATION_NAME} PRIVATE
    hal_display
    hal_input
    epass_nav
    epass_storage
    lvgl
    epass_fonts
    ${LIBDRM_LIBRARIES}
    ${FREETYPE_LIBRARIES}
    Threads::Threads
    atomic
    m
)

install(TARGETS ${APPLICATION_NAME}
    DESTINATION ebook_reader-v2
    COMPONENT applications)
install(FILES appconfig.json icon.png
    DESTINATION ebook_reader-v2
    COMPONENT applications)
