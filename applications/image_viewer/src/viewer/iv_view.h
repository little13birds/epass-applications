#pragma once

#include <stdbool.h>

typedef struct {
    int screen_w, screen_h;
    int img_w, img_h;
    int buf_w, buf_h; /* backing decoded buffer size (<= img_w/img_h when downsampled) */
    int rot_deg;      /* 0, 90, 180, 270 clockwise */
    float fit_scale;  /* scale factor that minimally fits oriented img in screen */
    float min_zoom;   /* relative to fit_scale: 1.0 normally, <1.0 for small images */
    float zoom;       /* relative to fit_scale: 1.0 = fit, up to max_zoom */
    float max_zoom;
    float pan_x, pan_y; /* offset in screen pixels from screen center */
} iv_view_t;

void iv_view_init(iv_view_t *v, int screen_w, int screen_h);
void iv_view_set_image(iv_view_t *v, int img_w, int img_h);
void iv_view_set_image_ex(iv_view_t *v, int img_w, int img_h, int buf_w, int buf_h);
void iv_view_fit(iv_view_t *v);
void iv_view_clamp(iv_view_t *v);
void iv_view_pan(iv_view_t *v, float dx, float dy);
void iv_view_zoom_at(iv_view_t *v, float factor, float cx, float cy);
bool iv_view_zoom_box(iv_view_t *v, int x0, int y0, int x1, int y1);
void iv_view_toggle_1to1(iv_view_t *v, float cx, float cy);
void iv_view_rotate_cw(iv_view_t *v);
float iv_view_abs_scale(const iv_view_t *v);
float iv_view_buffer_ratio(const iv_view_t *v);
float iv_view_buffer_scale(const iv_view_t *v);
float iv_view_native_1to1_zoom(const iv_view_t *v);
bool iv_view_can_pan(const iv_view_t *v);
void iv_view_oriented_size(const iv_view_t *v, int *out_w, int *out_h);
void iv_view_screen_rect(const iv_view_t *v, int *out_x, int *out_y,
                         int *out_w, int *out_h);
