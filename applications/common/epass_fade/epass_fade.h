#ifndef EPASS_FADE_H
#define EPASS_FADE_H

/*
 * Shared hardware-plane alpha fade transition (HAL_DISPLAY_LAYER_TOP).
 * Runs at ~60Hz using hal_idle() with zero LVGL software-render overhead.
 * Safely degrades to a no-op when the plane does not support alpha blending.
 */

#include "hal_display.h"
#include "hal_run.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    hal_display_t *drm;
    hal_buffer_t buf;
    bool ready;
} epass_fade_t;

static inline uint16_t epass_fade_rgb565(uint32_t rgb)
{
    return (uint16_t)((((rgb >> 16) & 0xffu) >> 3) << 11 |
                      (((rgb >> 8) & 0xffu) >> 2) << 5 |
                      ((rgb & 0xffu) >> 3));
}

static inline void epass_fade_fill(epass_fade_t *f, uint16_t rgb565)
{
    uint16_t *px;
    size_t count;
    if (!f || !f->ready || !f->buf.vaddr)
        return;
    px = (uint16_t *)f->buf.vaddr;
    count = ((size_t)f->buf.pitch / 2u) * (size_t)f->buf.height;
    for (size_t i = 0; i < count; ++i)
        px[i] = rgb565;
}

static inline bool epass_fade_init(epass_fade_t *f, hal_display_t *drm,
                                   int width, int height, uint16_t rgb565)
{
    if (!f)
        return false;
    memset(f, 0, sizeof(*f));
    if (!drm || width <= 0 || height <= 0)
        return false;
    if (!hal_display_layer_can_fade(drm, HAL_DISPLAY_LAYER_TOP))
        return false;
    if (hal_display_init_layer(drm, HAL_DISPLAY_LAYER_TOP, width, height,
                               HAL_DISPLAY_LAYER_MODE_RGB565) != 0)
        return false;
    if (hal_display_allocate_buffer(drm, HAL_DISPLAY_LAYER_TOP, &f->buf) != 0) {
        (void)hal_display_destroy_layer(drm, HAL_DISPLAY_LAYER_TOP);
        return false;
    }
    f->drm = drm;
    f->ready = true;
    epass_fade_fill(f, rgb565);
    return true;
}

static inline void epass_fade_run(epass_fade_t *f, int from, int to, int ms)
{
    const int step_ms = 16;
    int steps;
    if (!f || !f->ready || !f->drm)
        return;
    if (from < 0) from = 0;
    if (from > 255) from = 255;
    if (to < 0) to = 0;
    if (to > 255) to = 255;
    if (hal_display_mount_layer_alpha(f->drm, HAL_DISPLAY_LAYER_TOP, 0, 0,
                                      &f->buf, (uint8_t)from) < 0)
        return;
    steps = ms / step_ms;
    if (steps < 1)
        steps = 1;
    for (int i = 1; i <= steps; ++i) {
        hal_idle(step_ms);
        (void)hal_display_set_layer_alpha(
            f->drm, HAL_DISPLAY_LAYER_TOP,
            (uint8_t)(from + (to - from) * i / steps));
    }
    if (to == 0)
        (void)hal_display_disable_layer_sync(f->drm, HAL_DISPLAY_LAYER_TOP);
}

static inline void epass_fade_destroy(epass_fade_t *f)
{
    if (!f)
        return;
    if (f->ready && f->drm) {
        (void)hal_display_disable_layer_sync(f->drm, HAL_DISPLAY_LAYER_TOP);
        (void)hal_display_free_buffer(f->drm, HAL_DISPLAY_LAYER_TOP, &f->buf);
    }
    memset(f, 0, sizeof(*f));
}

#ifdef __cplusplus
}
#endif

#endif /* EPASS_FADE_H */
