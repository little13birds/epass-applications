#include "iv_view.h"

#include <math.h>
#include <stdlib.h>

static float clampf(float val, float lo, float hi)
{
    return val < lo ? lo : val > hi ? hi : val;
}

static void oriented_dims(int rot_deg, int w, int h, int *out_w, int *out_h)
{
    bool swap = (rot_deg == 90 || rot_deg == 270);
    if (out_w)
        *out_w = swap ? h : w;
    if (out_h)
        *out_h = swap ? w : h;
}

void iv_view_oriented_size(const iv_view_t *v, int *out_w, int *out_h)
{
    oriented_dims(v->rot_deg, v->img_w, v->img_h, out_w, out_h);
}

float iv_view_buffer_ratio(const iv_view_t *v)
{
    if (!v || v->img_w <= 0 || v->img_h <= 0 || v->buf_w <= 0 || v->buf_h <= 0)
        return 1.0f;
    float rx = (float)v->buf_w / (float)v->img_w;
    float ry = (float)v->buf_h / (float)v->img_h;
    float r = rx < ry ? rx : ry;
    return r > 0.0f ? r : 1.0f;
}

float iv_view_buffer_scale(const iv_view_t *v)
{
    float br = iv_view_buffer_ratio(v);
    if (!v || br <= 0.0f)
        return 1.0f;
    return iv_view_abs_scale(v) / br;
}

float iv_view_native_1to1_zoom(const iv_view_t *v)
{
    if (!v || v->fit_scale <= 0.0f)
        return 1.0f;
    return iv_view_buffer_ratio(v) / v->fit_scale;
}

bool iv_view_can_pan(const iv_view_t *v)
{
    if (!v || v->img_w <= 0 || v->img_h <= 0)
        return false;
    int ew = 0, eh = 0;
    iv_view_oriented_size(v, &ew, &eh);
    float s = iv_view_abs_scale(v);
    return (float)ew * s > (float)v->screen_w + 0.5f ||
           (float)eh * s > (float)v->screen_h + 0.5f;
}

static void recompute_fit(iv_view_t *v)
{
    int ew = 0, eh = 0;
    iv_view_oriented_size(v, &ew, &eh);
    if (v->screen_w <= 0 || v->screen_h <= 0 || ew <= 0 || eh <= 0) {
        v->fit_scale = 1.0f;
        v->min_zoom = 1.0f;
        v->max_zoom = 8.0f;
        return;
    }
    float sx = (float)v->screen_w / (float)ew;
    float sy = (float)v->screen_h / (float)eh;
    v->fit_scale = sx < sy ? sx : sy;
    if (v->fit_scale <= 0.0f)
        v->fit_scale = 1.0f;

    /* Allow small images (fit_scale > 1.0) to shrink back down to true 1:1. */
    float br = iv_view_buffer_ratio(v);
    float native_zoom = br / v->fit_scale;
    v->min_zoom = native_zoom < 1.0f ? native_zoom : 1.0f;
    if (v->min_zoom <= 0.0f)
        v->min_zoom = 1.0f;

    /* Ensure buffer-native 1:1 viewing is reachable while aligning with LVGL 32x buffer cap. */
    float want_max = native_zoom * 2.5f;
    if (want_max < 8.0f)
        want_max = 8.0f;
    if (want_max > 24.0f)
        want_max = 24.0f;
    float lv_cap_zoom = (32.0f * br) / v->fit_scale;
    if (lv_cap_zoom >= 1.0f && want_max > lv_cap_zoom)
        want_max = lv_cap_zoom;
    if (want_max < v->min_zoom)
        want_max = v->min_zoom;
    v->max_zoom = want_max;
}

void iv_view_init(iv_view_t *v, int screen_w, int screen_h)
{
    if (!v)
        return;
    v->screen_w = screen_w > 0 ? screen_w : 360;
    v->screen_h = screen_h > 0 ? screen_h : 640;
    v->img_w = 0;
    v->img_h = 0;
    v->buf_w = 0;
    v->buf_h = 0;
    v->rot_deg = 0;
    v->fit_scale = 1.0f;
    v->min_zoom = 1.0f;
    v->zoom = 1.0f;
    v->max_zoom = 8.0f;
    v->pan_x = 0.0f;
    v->pan_y = 0.0f;
}

void iv_view_set_image_ex(iv_view_t *v, int img_w, int img_h, int buf_w, int buf_h)
{
    if (!v)
        return;
    v->img_w = img_w > 0 ? img_w : 0;
    v->img_h = img_h > 0 ? img_h : 0;
    v->buf_w = buf_w > 0 ? buf_w : v->img_w;
    v->buf_h = buf_h > 0 ? buf_h : v->img_h;
    v->rot_deg = 0;
    recompute_fit(v);
    iv_view_fit(v);
}

void iv_view_set_image(iv_view_t *v, int img_w, int img_h)
{
    iv_view_set_image_ex(v, img_w, img_h, img_w, img_h);
}

void iv_view_fit(iv_view_t *v)
{
    if (!v)
        return;
    v->zoom = 1.0f;
    v->pan_x = 0.0f;
    v->pan_y = 0.0f;
}

float iv_view_abs_scale(const iv_view_t *v)
{
    if (!v)
        return 1.0f;
    return v->fit_scale * v->zoom;
}

void iv_view_clamp(iv_view_t *v)
{
    if (!v)
        return;
    v->zoom = clampf(v->zoom, v->min_zoom, v->max_zoom);
    int ew = 0, eh = 0;
    iv_view_oriented_size(v, &ew, &eh);
    if (ew <= 0 || eh <= 0) {
        v->pan_x = 0.0f;
        v->pan_y = 0.0f;
        return;
    }
    float s = iv_view_abs_scale(v);
    float dw = (float)ew * s;
    float dh = (float)eh * s;
    float lim_x = dw > (float)v->screen_w ? (dw - (float)v->screen_w) * 0.5f : 0.0f;
    float lim_y = dh > (float)v->screen_h ? (dh - (float)v->screen_h) * 0.5f : 0.0f;
    v->pan_x = clampf(v->pan_x, -lim_x, lim_x);
    v->pan_y = clampf(v->pan_y, -lim_y, lim_y);
}

void iv_view_pan(iv_view_t *v, float dx, float dy)
{
    if (!v)
        return;
    v->pan_x += dx;
    v->pan_y += dy;
    iv_view_clamp(v);
}

void iv_view_zoom_at(iv_view_t *v, float factor, float cx, float cy)
{
    if (!v || factor <= 0.0f || v->img_w <= 0 || v->img_h <= 0)
        return;
    float old_s = iv_view_abs_scale(v);
    float new_zoom = clampf(v->zoom * factor, v->min_zoom, v->max_zoom);
    float new_s = v->fit_scale * new_zoom;
    if (old_s <= 0.0f)
        return;
    float scx = (float)v->screen_w * 0.5f;
    float scy = (float)v->screen_h * 0.5f;
    float ratio = new_s / old_s;
    /* Keep the image coordinate beneath (cx, cy) stationary. */
    float ox = cx - (scx + v->pan_x);
    float oy = cy - (scy + v->pan_y);
    v->pan_x = (cx - scx) - ox * ratio;
    v->pan_y = (cy - scy) - oy * ratio;
    v->zoom = new_zoom;
    iv_view_clamp(v);
}

bool iv_view_zoom_box(iv_view_t *v, int x0, int y0, int x1, int y1)
{
    if (!v || v->img_w <= 0 || v->img_h <= 0)
        return false;
    int bw = abs(x1 - x0);
    int bh = abs(y1 - y0);
    if (bw < 8 || bh < 8)
        return false;
    float box_cx = (float)(x0 + x1) * 0.5f;
    float box_cy = (float)(y0 + y1) * 0.5f;
    float sx = (float)v->screen_w / (float)bw;
    float sy = (float)v->screen_h / (float)bh;
    float factor = sx < sy ? sx : sy;
    if (factor < 1.05f)
        return false;

    float old_s = iv_view_abs_scale(v);
    float new_zoom = clampf(v->zoom * factor, v->min_zoom, v->max_zoom);
    float new_s = v->fit_scale * new_zoom;
    if (old_s <= 0.0f)
        return false;

    float scx = (float)v->screen_w * 0.5f;
    float scy = (float)v->screen_h * 0.5f;
    float img_dx = (box_cx - (scx + v->pan_x)) / old_s;
    float img_dy = (box_cy - (scy + v->pan_y)) / old_s;
    v->zoom = new_zoom;
    v->pan_x = -img_dx * new_s;
    v->pan_y = -img_dy * new_s;
    iv_view_clamp(v);
    return true;
}

void iv_view_toggle_1to1(iv_view_t *v, float cx, float cy)
{
    if (!v || v->fit_scale <= 0.0f)
        return;
    /* Buffer-real 1:1 (avoids blurry digital upscaling of 1024px previews).
     * Clamp target to [min_zoom, max_zoom] and compare with 2% relative tolerance
     * so huge images never get stuck unable to toggle back to Fit. */
    float target_zoom = clampf(iv_view_native_1to1_zoom(v), v->min_zoom, v->max_zoom);
    float rel_diff = target_zoom > 0.0f ? fabsf(v->zoom - target_zoom) / target_zoom : 0.0f;
    if (rel_diff < 0.02f) {
        iv_view_fit(v);
        return;
    }
    iv_view_zoom_at(v, target_zoom / v->zoom, cx, cy);
}

void iv_view_rotate_cw(iv_view_t *v)
{
    if (!v)
        return;
    v->rot_deg = (v->rot_deg + 90) % 360;
    recompute_fit(v);
    iv_view_fit(v);
}

void iv_view_screen_rect(const iv_view_t *v, int *out_x, int *out_y,
                         int *out_w, int *out_h)
{
    int ew = 0, eh = 0;
    iv_view_oriented_size(v, &ew, &eh);
    float s = iv_view_abs_scale(v);
    int dw = (int)((float)ew * s + 0.5f);
    int dh = (int)((float)eh * s + 0.5f);
    int x = (int)((float)v->screen_w * 0.5f + v->pan_x - (float)dw * 0.5f + 0.5f);
    int y = (int)((float)v->screen_h * 0.5f + v->pan_y - (float)dh * 0.5f + 0.5f);
    if (out_x)
        *out_x = x;
    if (out_y)
        *out_y = y;
    if (out_w)
        *out_w = dw;
    if (out_h)
        *out_h = dh;
}
