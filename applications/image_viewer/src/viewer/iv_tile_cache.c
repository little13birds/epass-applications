#include "iv_tile_cache.h"

#include <stdlib.h>
#include <string.h>

static int floor_div_pos(int v, int d)
{
    return v >= 0 ? (v / d) : -(((-v - 1) / d) + 1);
}

static int slot_index_for(int tx, int ty)
{
    int sx = ((tx % IV_TILE_GRID) + IV_TILE_GRID) % IV_TILE_GRID;
    int sy = ((ty % IV_TILE_GRID) + IV_TILE_GRID) % IV_TILE_GRID;
    return sy * IV_TILE_GRID + sx;
}

static int view_zoom_key(const iv_view_t *view)
{
    float s = iv_view_abs_scale(view);
    int q = (int)(s * 1000.0f + 0.5f);
    return q > 0 ? q : 1;
}

bool iv_tile_cache_init(iv_tile_cache_t *tc, uint16_t bg_color)
{
    if (!tc)
        return false;
    memset(tc, 0, sizeof(*tc));
    tc->bg_color = bg_color;
    tc->generation = 1u;
    size_t tile_bytes = (size_t)IV_TILE_W * (size_t)IV_TILE_H * sizeof(uint16_t);
    for (int i = 0; i < IV_TILE_SLOTS; ++i) {
        tc->slots[i].pixels = malloc(tile_bytes);
        if (!tc->slots[i].pixels) {
            iv_tile_cache_destroy(tc);
            return false;
        }
    }
    tc->allocated = true;
    return true;
}

void iv_tile_cache_destroy(iv_tile_cache_t *tc)
{
    if (!tc)
        return;
    for (int i = 0; i < IV_TILE_SLOTS; ++i) {
        free(tc->slots[i].pixels);
        tc->slots[i].pixels = NULL;
        tc->slots[i].valid = false;
    }
    tc->allocated = false;
}

void iv_tile_cache_invalidate(iv_tile_cache_t *tc)
{
    if (!tc)
        return;
    tc->generation++;
    if (tc->generation == 0u)
        tc->generation = 1u;
    for (int i = 0; i < IV_TILE_SLOTS; ++i)
        tc->slots[i].valid = false;
}

void iv_tile_cache_reset_stats(iv_tile_cache_t *tc)
{
    if (!tc)
        return;
    memset(&tc->stats, 0, sizeof(tc->stats));
}

/*
 * Map an oriented output pixel (ox, oy) in [0, dw) x [0, dh) to raw source
 * pixel coordinates using Q16 fixed-point stepping (zero floats in inner loop).
 */
static void rasterize_rect_rgb565(const uint16_t *src, int src_w, int src_h,
                                  int rot_deg, int dw, int dh,
                                  int origin_x, int origin_y,
                                  uint16_t bg_color,
                                  uint16_t *dst, int dst_w, int dst_h, int dst_stride_px)
{
    if (!src || src_w <= 0 || src_h <= 0 || dw <= 0 || dh <= 0) {
        for (int y = 0; y < dst_h; ++y) {
            uint16_t *row = dst + (size_t)y * (size_t)dst_stride_px;
            for (int x = 0; x < dst_w; ++x)
                row[x] = bg_color;
        }
        return;
    }

    int ew = (rot_deg == 90 || rot_deg == 270) ? src_h : src_w;
    int eh = (rot_deg == 90 || rot_deg == 270) ? src_w : src_h;
    int32_t step_x_q16 = (int32_t)(((int64_t)ew << 16) / (int64_t)dw);
    int32_t step_y_q16 = (int32_t)(((int64_t)eh << 16) / (int64_t)dh);

    for (int ly = 0; ly < dst_h; ++ly) {
        uint16_t *row = dst + (size_t)ly * (size_t)dst_stride_px;
        int oy = origin_y + ly;
        if (oy < 0 || oy >= dh) {
            for (int lx = 0; lx < dst_w; ++lx)
                row[lx] = bg_color;
            continue;
        }
        int e_y = (int)(((int64_t)oy * (int64_t)step_y_q16) >> 16);
        if (e_y < 0) e_y = 0;
        if (e_y >= eh) e_y = eh - 1;

        int32_t ex_q16 = (int32_t)((int64_t)origin_x * (int64_t)step_x_q16);
        for (int lx = 0; lx < dst_w; ++lx, ex_q16 += step_x_q16) {
            int ox = origin_x + lx;
            if (ox < 0 || ox >= dw) {
                row[lx] = bg_color;
                continue;
            }
            int e_x = ex_q16 >> 16;
            if (e_x < 0) e_x = 0;
            if (e_x >= ew) e_x = ew - 1;

            int sx, sy;
            switch (rot_deg) {
            case 90:  sx = e_y;             sy = src_h - 1 - e_x; break;
            case 180: sx = src_w - 1 - e_x; sy = src_h - 1 - e_y; break;
            case 270: sx = src_w - 1 - e_y; sy = e_x; break;
            default:  sx = e_x;             sy = e_y; break;
            }
            row[lx] = src[(size_t)sy * (size_t)src_w + (size_t)sx];
        }
    }
}

void iv_render_direct_rgb565(const uint16_t *src_pixels, int src_w, int src_h,
                             const iv_view_t *view, uint16_t bg_color,
                             uint16_t *dst_fb, int fb_w, int fb_h, int fb_stride_px)
{
    if (!view || !dst_fb || fb_w <= 0 || fb_h <= 0)
        return;
    int ix = 0, iy = 0, iw = 0, ih = 0;
    iv_view_screen_rect(view, &ix, &iy, &iw, &ih);
    rasterize_rect_rgb565(src_pixels, src_w, src_h, view->rot_deg, iw, ih,
                          -ix, -iy, bg_color, dst_fb, fb_w, fb_h, fb_stride_px);
}

typedef struct {
    int tx, ty;
    int dist2;
} iv_miss_t;

int iv_tile_cache_compose(iv_tile_cache_t *tc,
                          const uint16_t *src_pixels, int src_w, int src_h,
                          const iv_view_t *view,
                          uint16_t *dst_fb, int fb_w, int fb_h, int fb_stride_px,
                          int max_renders_per_frame)
{
    if (!tc || !tc->allocated || !view || !dst_fb || fb_w <= 0 || fb_h <= 0)
        return 0;

    int ix = 0, iy = 0, iw = 0, ih = 0;
    iv_view_screen_rect(view, &ix, &iy, &iw, &ih);

    int zoom_q = view_zoom_key(view);
    if (zoom_q != tc->last_zoom_q || view->rot_deg != tc->last_rot_deg) {
        iv_tile_cache_invalidate(tc);
        tc->last_zoom_q = zoom_q;
        tc->last_rot_deg = view->rot_deg;
    }

    int world_x0 = -ix;
    int world_y0 = -iy;
    int world_x1 = world_x0 + fb_w - 1;
    int world_y1 = world_y0 + fb_h - 1;

    int tx0 = floor_div_pos(world_x0, IV_TILE_W);
    int ty0 = floor_div_pos(world_y0, IV_TILE_H);
    int tx1 = floor_div_pos(world_x1, IV_TILE_W);
    int ty1 = floor_div_pos(world_y1, IV_TILE_H);

    int center_wx = world_x0 + fb_w / 2;
    int center_wy = world_y0 + fb_h / 2;

    iv_miss_t misses[IV_TILE_SLOTS];
    int miss_count = 0;
    for (int ty = ty0; ty <= ty1; ++ty) {
        for (int tx = tx0; tx <= tx1; ++tx) {
            int si = slot_index_for(tx, ty);
            const iv_tile_slot_t *slot = &tc->slots[si];
            if (slot->valid && slot->generation == tc->generation &&
                slot->zoom_q == zoom_q && slot->rot_deg == view->rot_deg &&
                slot->tx == tx && slot->ty == ty) {
                tc->stats.cache_hits++;
            } else {
                tc->stats.cache_misses++;
                if (miss_count < IV_TILE_SLOTS) {
                    int tcx = tx * IV_TILE_W + (IV_TILE_W / 2);
                    int tcy = ty * IV_TILE_H + (IV_TILE_H / 2);
                    int dx = tcx - center_wx;
                    int dy = tcy - center_wy;
                    misses[miss_count].tx = tx;
                    misses[miss_count].ty = ty;
                    misses[miss_count].dist2 = dx * dx + dy * dy;
                    miss_count++;
                }
            }
        }
    }

    for (int i = 1; i < miss_count; ++i) {
        iv_miss_t key = misses[i];
        int j = i - 1;
        while (j >= 0 && misses[j].dist2 > key.dist2) {
            misses[j + 1] = misses[j];
            j--;
        }
        misses[j + 1] = key;
    }

    int render_limit = (max_renders_per_frame > 0 && max_renders_per_frame < miss_count)
                           ? max_renders_per_frame
                           : miss_count;
    for (int i = 0; i < render_limit; ++i) {
        int tx = misses[i].tx;
        int ty = misses[i].ty;
        iv_tile_slot_t *slot = &tc->slots[slot_index_for(tx, ty)];
        rasterize_rect_rgb565(src_pixels, src_w, src_h, view->rot_deg, iw, ih,
                              tx * IV_TILE_W, ty * IV_TILE_H,
                              tc->bg_color, slot->pixels,
                              IV_TILE_W, IV_TILE_H, IV_TILE_W);
        slot->generation = tc->generation;
        slot->zoom_q = zoom_q;
        slot->rot_deg = view->rot_deg;
        slot->tx = tx;
        slot->ty = ty;
        slot->valid = true;
        tc->stats.tiles_rendered++;
        tc->stats.pixels_rendered += (uint64_t)IV_TILE_W * (uint64_t)IV_TILE_H;
    }

    for (int ty = ty0; ty <= ty1; ++ty) {
        int tile_wy0 = ty * IV_TILE_H;
        int y_start = tile_wy0 > world_y0 ? tile_wy0 : world_y0;
        int y_end = (tile_wy0 + IV_TILE_H) < (world_y1 + 1)
                        ? (tile_wy0 + IV_TILE_H)
                        : (world_y1 + 1);
        for (int tx = tx0; tx <= tx1; ++tx) {
            int tile_wx0 = tx * IV_TILE_W;
            int x_start = tile_wx0 > world_x0 ? tile_wx0 : world_x0;
            int x_end = (tile_wx0 + IV_TILE_W) < (world_x1 + 1)
                            ? (tile_wx0 + IV_TILE_W)
                            : (world_x1 + 1);
            int copy_w = x_end - x_start;
            if (copy_w <= 0 || y_end <= y_start)
                continue;
            const iv_tile_slot_t *slot = &tc->slots[slot_index_for(tx, ty)];
            bool hit = slot->valid && slot->generation == tc->generation &&
                       slot->zoom_q == zoom_q && slot->rot_deg == view->rot_deg &&
                       slot->tx == tx && slot->ty == ty;
            size_t row_bytes = (size_t)copy_w * sizeof(uint16_t);
            for (int wy = y_start; wy < y_end; ++wy) {
                int dy = wy - world_y0;
                int dx = x_start - world_x0;
                uint16_t *dst_row = dst_fb + (size_t)dy * (size_t)fb_stride_px + (size_t)dx;
                if (hit) {
                    const uint16_t *src_row = slot->pixels +
                                              (size_t)(wy - tile_wy0) * (size_t)IV_TILE_W +
                                              (size_t)(x_start - tile_wx0);
                    memcpy(dst_row, src_row, row_bytes);
                    tc->stats.bytes_copied += row_bytes;
                } else {
                    for (int k = 0; k < copy_w; ++k)
                        dst_row[k] = tc->bg_color;
                }
            }
        }
    }

    return miss_count - render_limit;
}
