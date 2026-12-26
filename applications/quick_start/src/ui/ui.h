#pragma once

#include "port/platform.h"

#include <stdbool.h>

typedef struct {
    bool first_boot;
    const char *topic;
    bool return_mode;
} tutorial_ui_opts_t;

typedef struct tutorial_ui tutorial_ui_t;

tutorial_ui_t *tutorial_ui_create(tutorial_platform_t *platform);
tutorial_ui_t *tutorial_ui_create_ex(tutorial_platform_t *platform,
                                     const tutorial_ui_opts_t *opts);
void tutorial_ui_handle_key(tutorial_ui_t *ui, tutorial_key_t key);
void tutorial_ui_tick(tutorial_ui_t *ui);
bool tutorial_ui_should_exit(const tutorial_ui_t *ui);
bool tutorial_ui_should_mark_done(const tutorial_ui_t *ui);
void tutorial_ui_destroy(tutorial_ui_t *ui);
