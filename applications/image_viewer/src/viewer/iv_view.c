#include "iv_view.h"

#include <math.h>
#include <stdlib.h>

static float clampf(float val, float lo, float hi)
{
    return val < lo ? lo : val > hi ? hi : val;
}

void iv_view_oriented_size(const iv_view_t *v, int *out_w, int *out_h)
{
    bool swap = (v->rot_deg == 90 || v->rot_deg == 270);
    if (out_w)
        *out_w = swap ? v->img_h : v->img_w;
    if (out_h)
        *out_h = swap ? v->img_w : v->img_h;
}

static void recompute_fit(iv_view_t *v)
{
    int ew = 0, eh = 0;
    iv_view_oriented_size(v, &ew, &eh);
    if (v->screen_w <= 0 || v->screen_h <= 0 || ew <= 0 || eh <= 0) {
        v->fit_scale = 1.0f;
        return;
    }
    float sx = (float)v->screen_w / (float)ew;
    float sy = (float)v->screen_h / (float)eh;
    v->fit_scale = sx < sy ? sx : sy;
    if (v->fit_scale <= 0.0f)
        v->fit_scale = 1.0f;
    /* Ensure 1:1 native pixel viewing is reachable for large images. */
    float native_zoom = 1.0f / v->fit_scale;
    float want_max = native_zoom * 2.5f;
    if (want_max < 8.0f)
        want_max = 8.0f;
    if (want_max > 24.0f)
        want_max = 24.0f;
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
    v->rot_deg = 0;
    v->fit_scale = 1.0f;
    v->zoom = 1.0f;
    v->max_zoom = 8.0f;
    v->pan_x = 0.0f;
    v->pan_y = 0.0f;
}

void iv_view_set_image(iv_view_t *v, int img_w, int img_h)
{
    if (!v)
        return;
    v->img_w = img_w > 0 ? img_w : 0;
    v->img_h = img_h > 0 ? img_h : 0;
    v->rot_deg = 0;
    recompute_fit(v);
    iv_view_fit(v);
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
    v->zoom = clampf(v->zoom, 1.0f, v->max_zoom);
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
    float new_zoom = clampf(v->zoom * factor, 1.0f, v->max_zoom);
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
    float new_zoom = clampf(v->zoom * factor, 1.0f, v->max_zoom);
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
    float target_zoom = 1.0f / v->fit_scale;
    if (target_zoom < 1.0f)
        target_zoom = 1.0f;
    if (fabsf(v->zoom - target_zoom) < 0.05f || (target_zoom <= 1.05f && v->zoom > 1.05f)) {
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
