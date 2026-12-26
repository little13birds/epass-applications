#pragma once

#include "hal_display.h"
#include "hal_input.h"
#include "../../../common/epass_fade/epass_fade.h"
#include <lvgl.h>
#include <stdbool.h>

typedef struct {
    hal_display_t drm;
    hal_buffer_t buffers[2];
    epass_fade_t fade;
    lv_display_t *display;
    hal_input_t input;
    int width, height;
} iv_platform_t;

bool iv_platform_init(iv_platform_t *platform);
void iv_platform_destroy(iv_platform_t *platform);
bool iv_platform_next_event(iv_platform_t *platform, hal_input_event_t *event);
void iv_platform_fade(iv_platform_t *platform, int from, int to, int ms);
void iv_platform_set_fade_color(iv_platform_t *platform, uint32_t rgb888);
