#pragma once

#include "iv_view.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * 3x3 toroidal RGB565 tile cache for panning/zooming on low-RAM ARM9 (F1C200S).
 *   - 9 fixed slots x 240x320 RGB565 = 1.32 MiB (zero tile-to-tile memmove).
 *   - Mathematically collision-free for 360x640:
 *       ceil(360 / 240) + 1 = 3 cols  (720 px)
 *       ceil(640 / 320) + 1 = 3 rows  (960 px)
 *   - Tiles are keyed by (generation, zoom_q, rot_deg, tx, ty) and rendered at
 *     most once per view configuration; pure panning only row-copies from the
 *     2..9 visible cached tiles into the viewport framebuffer.
 */
enum {
    IV_TILE_W     = 240,
    IV_TILE_H     = 320,
    IV_TILE_GRID  = 3,
    IV_TILE_SLOTS = IV_TILE_GRID * IV_TILE_GRID, /* 9 */
};

typedef struct {
    uint16_t *pixels;
    uint32_t generation;
    int zoom_q;
    int rot_deg;
    int tx, ty;
    bool valid;
} iv_tile_slot_t;

typedef struct {
    uint64_t cache_hits;
    uint64_t cache_misses;
    uint64_t tiles_rendered;
    uint64_t pixels_rendered;
    uint64_t bytes_copied;
} iv_tile_stats_t;

typedef struct {
    iv_tile_slot_t slots[IV_TILE_SLOTS];
    uint32_t generation;
    int last_zoom_q;
    int last_rot_deg;
    uint16_t bg_color;
    iv_tile_stats_t stats;
    bool allocated;
} iv_tile_cache_t;

bool iv_tile_cache_init(iv_tile_cache_t *tc, uint16_t bg_color);
void iv_tile_cache_destroy(iv_tile_cache_t *tc);
void iv_tile_cache_invalidate(iv_tile_cache_t *tc);
void iv_tile_cache_reset_stats(iv_tile_cache_t *tc);

/* Composite the visible 360x640 viewport from cached tiles (rasterizing up to
 * max_renders_per_frame missing tiles, prioritized by distance to center;
 * 0 means render all needed misses immediately). */
int iv_tile_cache_compose(iv_tile_cache_t *tc,
                          const uint16_t *src_pixels, int src_w, int src_h,
                          const iv_view_t *view,
                          uint16_t *dst_fb, int fb_w, int fb_h, int fb_stride_px,
                          int max_renders_per_frame);

/* Direct uncached baseline rasterizer (for correctness checks & benchmarking). */
void iv_render_direct_rgb565(const uint16_t *src_pixels, int src_w, int src_h,
                             const iv_view_t *view, uint16_t bg_color,
                             uint16_t *dst_fb, int fb_w, int fb_h, int fb_stride_px);
