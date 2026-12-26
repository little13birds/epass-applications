set(APPLICATION_NAME quick_start)

# 纯逻辑部分独立成库, 供单测复用 (device-tree 解析 / VE 判定 / 手册目录导航不碰硬件)
add_library(quick_start_core STATIC
    src/system/sysinfo.c
    src/system/storage.c
    src/system/ve_check.c
    src/guide/guide_catalog.c
    src/guide/topics/topic_basics.c
    src/guide/topics/topic_system.c
    src/guide/topics/topic_maintenance.c
    src/guide/topics/topic_sonix.c
    src/guide/topics/topic_video.c
    src/guide/topics/topic_recorder.c
    src/guide/topics/topic_ebook.c
    src/guide/topics/topic_image.c
    src/guide/topics/topic_emulator.c
    src/guide/topics/topic_imu_cube.c
    src/guide/topics/topic_wallpaper.c
)
target_compile_features(quick_start_core PUBLIC c_std_11)
target_include_directories(quick_start_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src/system
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guide)
target_compile_options(quick_start_core PRIVATE
    -Wall -Wextra -Wpedantic)
target_link_libraries(quick_start_core PUBLIC pthread)

add_executable(${APPLICATION_NAME}
    src/main.c
    src/port/platform.c
    src/ui/ui.c
)
set_target_properties(${APPLICATION_NAME} PROPERTIES OUTPUT_NAME "quick_start-v2")
target_compile_features(${APPLICATION_NAME} PRIVATE c_std_11)
target_include_directories(${APPLICATION_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/port
    ${CMAKE_CURRENT_SOURCE_DIR}/src/ui
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guide
    ${LIBDRM_INCLUDE_DIRS}
    ${FREETYPE_INCLUDE_DIRS}
)
target_compile_options(${APPLICATION_NAME} PRIVATE
    -Wall -Wextra -Wpedantic
    ${LIBDRM_CFLAGS_OTHER}
    ${FREETYPE_CFLAGS_OTHER}
)
target_link_libraries(${APPLICATION_NAME} PRIVATE
    hal_display
    quick_start_core
    hal_input
    lvgl
    epass_fonts
    PNG::PNG
    ${LIBDRM_LIBRARIES}
    ${FREETYPE_LIBRARIES}
    pthread
    m
)

option(QUICK_START_PREVIEW "Build quick_start offscreen page preview tool" OFF)
if(QUICK_START_PREVIEW)
    add_executable(quick_start_preview
        tools/preview.c
        src/ui/ui.c
        src/port/platform.c
    )
    target_compile_features(quick_start_preview PRIVATE c_std_11)
    target_include_directories(quick_start_preview PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/src/port
        ${CMAKE_CURRENT_SOURCE_DIR}/src/guide
        ${LIBDRM_INCLUDE_DIRS}
        ${FREETYPE_INCLUDE_DIRS}
    )
    target_link_libraries(quick_start_preview PRIVATE
        hal_display quick_start_core hal_input lvgl epass_fonts PNG::PNG
        ${LIBDRM_LIBRARIES} ${FREETYPE_LIBRARIES} pthread m)
endif()

if(BUILD_TESTING)
    add_executable(quick_start_tests tests/test_logic.c)
    target_compile_features(quick_start_tests PRIVATE c_std_11)
    target_compile_options(quick_start_tests PRIVATE
        -UNDEBUG -Wall -Wextra -Wpedantic -Werror)
    target_link_libraries(quick_start_tests PRIVATE quick_start_core)
    add_test(NAME quick_start_logic COMMAND quick_start_tests)
endif()

install(TARGETS ${APPLICATION_NAME}
    DESTINATION quick_start-v2
    COMPONENT applications)
install(FILES appconfig.json icon.png
    DESTINATION quick_start-v2
    COMPONENT applications)
install(DIRECTORY assets
    DESTINATION quick_start-v2
    COMPONENT applications)
