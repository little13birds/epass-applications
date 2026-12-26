#pragma once

#include "hal_display.h"
#include "hal_input.h"
#include "../../../common/epass_fade/epass_fade.h"
#include <lvgl.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    VP_KEY_NONE = 0,
    VP_KEY_PREV,
    VP_KEY_NEXT,
    VP_KEY_ENTER,
    VP_KEY_BACK
} vp_key_t;

/* UI 要测长按/连按，所以上报按下与抬起(repeat 也算按下) */
typedef struct {
    vp_key_t key;
    bool pressed;
    bool repeat;
} vp_key_event_t;

typedef struct {
    hal_display_t drm;
    /* ARGB8888 full-screen overlay supporting per-pixel alpha & CW rotation. */
    hal_buffer_t ov_buffer;
    uint8_t *draw_buf;
    size_t draw_buf_bytes;
    lv_display_t *display;
    bool ui_visible;
    bool ov_mounted;
    int rotation;               /* 0 / 90 / 180 / 270 CW matching cedrus-rotate */
    int logical_w, logical_h;   /* swapped when rotation is 90/270 */
    int ui_height;              /* kept for test compatibility (0=hidden, >0=visible) */
    hal_buffer_t probe_buffers[2];
    bool probe_enabled;
    int probe_phase;
    unsigned probe_buffer;
    uint32_t probe_start_ms, probe_next_flip_ms;
    hal_input_t input;
    int width, height;          /* 物理整屏 */
    int bar_width, bar_height;
    epass_fade_t fade;
} vp_platform_t;

bool vp_platform_init(vp_platform_t *platform);
void vp_platform_destroy(vp_platform_t *platform);

/* 取一条按键事件；无事件返回 false。一次主循环内应循环取空。 */
bool vp_platform_read_key_event(vp_platform_t *platform, vp_key_event_t *ev);

void vp_platform_show_ui(vp_platform_t *platform, int height);
void vp_platform_fade(vp_platform_t *platform, int from, int to, int ms);
void vp_platform_set_rotation(vp_platform_t *platform, int angle);
int vp_platform_get_rotation(const vp_platform_t *platform);
int vp_platform_logical_width(const vp_platform_t *platform);
int vp_platform_logical_height(const vp_platform_t *platform);

uint32_t vp_platform_probe_tick(vp_platform_t *platform);
