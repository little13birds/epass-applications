set(APPLICATION_NAME image_viewer)

add_executable(${APPLICATION_NAME}
    src/main.c
    src/port/platform.c
    src/viewer/gallery.c
    src/viewer/iv_view.c
    src/viewer/iv_gesture.c
    src/ui/ui.c
    ../common/epass_motion/attitude.c
    ../common/epass_motion/sensor.c
    ../common/epass_motion/epass_imu_cursor.c
)
set_target_properties(${APPLICATION_NAME} PROPERTIES OUTPUT_NAME "image_viewer-v2")

target_include_directories(${APPLICATION_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/port
    ${CMAKE_CURRENT_SOURCE_DIR}/src/viewer
    ${CMAKE_CURRENT_SOURCE_DIR}/src/ui
    ${CMAKE_CURRENT_SOURCE_DIR}/../common/epass_motion
    ${CMAKE_CURRENT_SOURCE_DIR}/../common/epass_nav
    ${CMAKE_CURRENT_SOURCE_DIR}/../common/epass_storage
    ${LIBDRM_INCLUDE_DIRS}
    ${FREETYPE_INCLUDE_DIRS}
)

target_compile_definitions(${APPLICATION_NAME} PRIVATE _FILE_OFFSET_BITS=64)
target_compile_options(${APPLICATION_NAME} PRIVATE
    -Wall -Wextra -Wpedantic
    ${LIBDRM_CFLAGS_OTHER}
    ${FREETYPE_CFLAGS_OTHER}
)

target_link_libraries(${APPLICATION_NAME} PRIVATE
    hal_display
    hal_input
    epass_nav
    epass_storage
    lvgl
    epass_fonts
    PNG::PNG
    ${LIBDRM_LIBRARIES}
    ${FREETYPE_LIBRARIES}
    pthread
    m
)

install(TARGETS ${APPLICATION_NAME}
    DESTINATION image_viewer-v2
    COMPONENT applications)
install(FILES appconfig.json icon.png
    DESTINATION image_viewer-v2
    COMPONENT applications)
