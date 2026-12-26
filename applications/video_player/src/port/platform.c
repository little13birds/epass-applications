#include "platform.h"
#include "config.h"
#include "utils/log.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static uint32_t tick_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000);
}

static int normalize_angle(int angle)
{
    if (angle == 90 || angle == 180 || angle == 270)
        return angle;
    return 0;
}

static void blit_rotated(vp_platform_t *platform, const lv_area_t *area, const uint8_t *pixels)
{
    const int pw = platform->width;
    const int ph = platform->height;
    const int stride = (int)(platform->ov_buffer.pitch / 4u);
    uint32_t *dst = (uint32_t *)platform->ov_buffer.vaddr;
    const uint32_t *src = (const uint32_t *)pixels;
    const int ax1 = area->x1, ay1 = area->y1;
    const int aw = area->x2 - area->x1 + 1;
    const int ah = area->y2 - area->y1 + 1;
    const int rot = platform->rotation;

    if (!dst || aw <= 0 || ah <= 0)
        return;

    if (rot == 0) {
        for (int y = 0; y < ah; ++y) {
            int dy = ay1 + y;
            if (dy < 0 || dy >= ph) continue;
            memcpy(dst + dy * stride + ax1, src + y * aw, (size_t)aw * 4u);
        }
    } else if (rot == 90) {
        /* 90 deg CW: logical (lx, ly) -> physical (W - 1 - ly, lx) */
        for (int y = 0; y < ah; ++y) {
            int dx = pw - 1 - (ay1 + y);
            if (dx < 0 || dx >= pw) continue;
            const uint32_t *row = src + y * aw;
            for (int x = 0; x < aw; ++x) {
                int dy = ax1 + x;
                if (dy >= 0 && dy < ph)
                    dst[dy * stride + dx] = row[x];
            }
        }
    } else if (rot == 180) {
        for (int y = 0; y < ah; ++y) {
            int dy = ph - 1 - (ay1 + y);
            if (dy < 0 || dy >= ph) continue;
            const uint32_t *row = src + y * aw;
            uint32_t *drow = dst + dy * stride;
            for (int x = 0; x < aw; ++x) {
                int dx = pw - 1 - (ax1 + x);
                if (dx >= 0 && dx < pw)
                    drow[dx] = row[x];
            }
        }
    } else {
        /* 270 deg CW: logical (lx, ly) -> physical (ly, H - 1 - lx) */
        for (int y = 0; y < ah; ++y) {
            int dx = ay1 + y;
            if (dx < 0 || dx >= pw) continue;
            const uint32_t *row = src + y * aw;
            for (int x = 0; x < aw; ++x) {
                int dy = ph - 1 - (ax1 + x);
                if (dy >= 0 && dy < ph)
                    dst[dy * stride + dx] = row[x];
            }
        }
    }
}

static void flush_cb(lv_display_t *display, const lv_area_t *area, uint8_t *pixels)
{
    vp_platform_t *platform = lv_display_get_user_data(display);
    if (platform->ui_visible)
        blit_rotated(platform, area, pixels);
    if (lv_display_flush_is_last(display) && platform->ui_visible && !platform->ov_mounted) {
        if (hal_display_mount_layer(&platform->drm, HAL_DISPLAY_LAYER_OVERLAY,
                                    0, 0, &platform->ov_buffer) == 0)
            platform->ov_mounted = true;
    }
    lv_display_flush_ready(display);
}

enum {
    PROBE_OFF, PROBE_STATIC, PROBE_FLIP, PROBE_PHASES,
    PROBE_PHASE_MS = 18000, PROBE_FLIP_MS = 33,
    PROBE_WIDTH = 16, PROBE_HEIGHT = 4,
};

static void probe_mount(vp_platform_t *platform)
{
    int x = platform->probe_phase == PROBE_STATIC ? 0 : platform->width - PROBE_WIDTH;
    int y = platform->height - PROBE_HEIGHT;
    if (hal_display_mount_layer(&platform->drm, HAL_DISPLAY_LAYER_UI, x, y,
                                &platform->probe_buffers[platform->probe_buffer]) < 0) {
        log_warn("display probe mount failed");
        platform->probe_enabled = false;
        hal_display_disable_layer_sync(&platform->drm, HAL_DISPLAY_LAYER_UI);
    }
}

uint32_t vp_platform_probe_tick(vp_platform_t *platform)
{
    if (!platform->probe_enabled || platform->ui_visible)
        return UINT32_MAX;
    uint32_t now = tick_ms();
    int phase = ((now - platform->probe_start_ms) / PROBE_PHASE_MS) % PROBE_PHASES;
    if (phase != platform->probe_phase) {
        platform->probe_phase = phase;
        platform->probe_buffer = 0;
        platform->probe_next_flip_ms = now + PROBE_FLIP_MS;
        static const char *const names[] = {"OFF", "STATIC left", "FLIP right"};
        log_info("display probe t=%u phase=%s", now, names[phase]);
        if (phase == PROBE_OFF)
            hal_display_disable_layer_sync(&platform->drm, HAL_DISPLAY_LAYER_UI);
        else
            probe_mount(platform);
    } else if (phase == PROBE_FLIP && (int32_t)(now - platform->probe_next_flip_ms) >= 0) {
        platform->probe_next_flip_ms += PROBE_FLIP_MS;
        if ((int32_t)(now - platform->probe_next_flip_ms) >= 0)
            platform->probe_next_flip_ms = now + PROBE_FLIP_MS;
        platform->probe_buffer ^= 1;
        probe_mount(platform);
    }
    if (!platform->probe_enabled || phase != PROBE_FLIP)
        return UINT32_MAX;
    int32_t wait = (int32_t)(platform->probe_next_flip_ms - tick_ms());
    return wait > 0 ? (uint32_t)wait : 1;
}

static void probe_init(vp_platform_t *platform)
{
    FILE *config = fopen("/sd/config/video_player/display-test.txt", "r");
    if (!config)
        return;
    char mode[16] = {0};
    (void)fscanf(config, "%15s", mode);
    fclose(config);
    if (strcmp(mode, "decode") == 0) {
        log_info("decode timing probe: no periodic UI commits in fullscreen");
        return;
    }
    if (hal_display_init_layer(&platform->drm, HAL_DISPLAY_LAYER_UI,
                               platform->width, platform->height,
                               HAL_DISPLAY_LAYER_MODE_RGB565) < 0)
        return;
    for (unsigned i = 0; i < 2; ++i) {
        hal_buffer_t *buffer = &platform->probe_buffers[i];
        if (hal_display_allocate_buffer_sized(&platform->drm, HAL_DISPLAY_LAYER_UI,
                                               PROBE_WIDTH, PROBE_HEIGHT, buffer) < 0) {
            log_warn("display probe buffer unavailable");
            return;
        }
        memset(buffer->vaddr, 0, buffer->size);
    }
    platform->probe_enabled = true;
    platform->probe_phase = -1;
    platform->probe_start_ms = tick_ms();
    log_info("display probe enabled: 18s OFF, 18s STATIC left, 18s FLIP right");
}

bool vp_platform_init(vp_platform_t *platform)
{
    memset(platform, 0, sizeof(*platform));
    if (hal_display_init(&platform->drm) < 0)
        return false;
    platform->width = platform->drm.conn->modes[0].hdisplay;
    platform->height = platform->drm.conn->modes[0].vdisplay;
    platform->logical_w = platform->width;
    platform->logical_h = platform->height;
    platform->rotation = 0;
    platform->bar_width = platform->width;
    platform->bar_height = VP_BAR_HEIGHT_REF * platform->width / VP_BAR_WIDTH_REF;

    if (hal_display_init_layer_ex(&platform->drm, HAL_DISPLAY_LAYER_VIDEO,
                                  platform->width, platform->height,
                                  HAL_DISPLAY_LAYER_MODE_MB32_NV12,
                                  VDEC_CAPTURE_BUF_MAX_SMALL + MP_SMOOTH_BUFS_MAX + 4) < 0)
        goto fail;

    /* Use OVERLAY (ARGB8888, only layer with per-pixel alpha on DEBE) so
     * playback bars, floating popups, subtitles and volume pills composite
     * cleanly over live playing video in any 0/90/180/270 orientation. */
    if (hal_display_init_layer(&platform->drm, HAL_DISPLAY_LAYER_OVERLAY,
                               platform->width, platform->height,
                               HAL_DISPLAY_LAYER_MODE_ARGB8888) < 0 ||
        hal_display_allocate_buffer(&platform->drm, HAL_DISPLAY_LAYER_OVERLAY,
                                    &platform->ov_buffer) < 0)
        goto fail;
    memset(platform->ov_buffer.vaddr, 0, platform->ov_buffer.size);

    /* Ensure the higher opaque UI layer stays off during normal video playback. */
    (void)hal_display_disable_layer_sync(&platform->drm, HAL_DISPLAY_LAYER_UI);

    int max_dim = platform->width > platform->height ? platform->width : platform->height;
    platform->draw_buf_bytes = (size_t)max_dim * 80u * 4u;
    platform->draw_buf = malloc(platform->draw_buf_bytes);
    if (!platform->draw_buf)
        goto fail;

    lv_init();
    lv_tick_set_cb(tick_ms);
    platform->display = lv_display_create(platform->width, platform->height);
    if (!platform->display)
        goto fail;
    lv_display_set_color_format(platform->display, LV_COLOR_FORMAT_ARGB8888);
    lv_display_set_user_data(platform->display, platform);
    lv_display_set_flush_cb(platform->display, flush_cb);
    lv_display_set_buffers(platform->display, platform->draw_buf, NULL,
                           (uint32_t)platform->draw_buf_bytes,
                           LV_DISPLAY_RENDER_MODE_PARTIAL);

    if (hal_input_init(&platform->input) <= 0)
        goto fail;
    (void)epass_fade_init(&platform->fade, &platform->drm,
                          platform->width, platform->height,
                          epass_fade_rgb565(0x181818u));
    probe_init(platform);
    return true;
fail:
    vp_platform_destroy(platform);
    return false;
}

bool vp_platform_read_key_event(vp_platform_t *platform, vp_key_event_t *ev)
{
    hal_input_event_t hev;
    if (!hal_input_next_event(&platform->input, &hev))
        return false;
    switch (hev.key) {
    case HAL_KEY_1: ev->key = VP_KEY_PREV; break;
    case HAL_KEY_2: ev->key = VP_KEY_NEXT; break;
    case HAL_KEY_3: ev->key = VP_KEY_ENTER; break;
    default:        ev->key = VP_KEY_BACK; break;
    }
    ev->pressed = hev.pressed;
    ev->repeat = hev.repeat;
    return true;
}

void vp_platform_set_rotation(vp_platform_t *platform, int angle)
{
    int norm = normalize_angle(angle);
    if (norm == platform->rotation)
        return;
    platform->rotation = norm;
    platform->logical_w = (norm == 90 || norm == 270) ? platform->height : platform->width;
    platform->logical_h = (norm == 90 || norm == 270) ? platform->width : platform->height;
    if (platform->ov_buffer.vaddr)
        memset(platform->ov_buffer.vaddr, 0, platform->ov_buffer.size);
    if (platform->display) {
        lv_display_set_resolution(platform->display, platform->logical_w, platform->logical_h);
        if (platform->ui_visible) {
            lv_obj_invalidate(lv_display_get_screen_active(platform->display));
            lv_obj_invalidate(lv_layer_top());
        }
    }
}

int vp_platform_get_rotation(const vp_platform_t *platform)
{
    return platform ? platform->rotation : 0;
}

int vp_platform_logical_width(const vp_platform_t *platform)
{
    return platform ? platform->logical_w : 0;
}

int vp_platform_logical_height(const vp_platform_t *platform)
{
    return platform ? platform->logical_h : 0;
}

void vp_platform_show_ui(vp_platform_t *platform, int height)
{
    bool want = height > 0;
    platform->ui_height = height;
    if (platform->probe_enabled)
        log_info("display probe t=%u ui_height=%d", tick_ms(), height);
    if (!want) {
        if (!platform->ui_visible)
            return;
        platform->ui_visible = false;
        platform->ov_mounted = false;
        hal_display_disable_layer_sync(&platform->drm, HAL_DISPLAY_LAYER_OVERLAY);
        if (platform->probe_enabled) {
            platform->probe_start_ms = tick_ms();
            platform->probe_phase = -1;
            vp_platform_probe_tick(platform);
        }
        return;
    }
    if (!platform->ui_visible) {
        if (platform->ov_buffer.vaddr)
            memset(platform->ov_buffer.vaddr, 0, platform->ov_buffer.size);
        platform->ui_visible = true;
        platform->ov_mounted = false;
        lv_obj_invalidate(lv_display_get_screen_active(platform->display));
        lv_obj_invalidate(lv_layer_top());
        lv_refr_now(platform->display);
    }
}

void vp_platform_fade(vp_platform_t *platform, int from, int to, int ms)
{
    if (!platform)
        return;
    epass_fade_run(&platform->fade, from, to, ms);
}

void vp_platform_destroy(vp_platform_t *platform)
{
    epass_fade_destroy(&platform->fade);
    hal_input_destroy(&platform->input);
    if (platform->display)
        lv_display_delete(platform->display);
    free(platform->draw_buf);
    if (platform->probe_buffers[0].vaddr || platform->probe_buffers[1].vaddr)
        hal_display_disable_layer_sync(&platform->drm, HAL_DISPLAY_LAYER_UI);
    for (unsigned i = 0; i < 2; ++i) {
        if (platform->probe_buffers[i].vaddr)
            hal_display_free_buffer(&platform->drm, HAL_DISPLAY_LAYER_UI, &platform->probe_buffers[i]);
    }
    if (platform->ov_buffer.vaddr) {
        hal_display_disable_layer_sync(&platform->drm, HAL_DISPLAY_LAYER_OVERLAY);
        hal_display_free_buffer(&platform->drm, HAL_DISPLAY_LAYER_OVERLAY, &platform->ov_buffer);
    }
    hal_display_destroy(&platform->drm);
    memset(platform, 0, sizeof(*platform));
}
