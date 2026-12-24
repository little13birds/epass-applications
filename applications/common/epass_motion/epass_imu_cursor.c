#include "epass_imu_cursor.h"

#include <math.h>
#include <string.h>

/* Match epass_theme.h tokens without pulling LVGL headers into pure C targets. */
enum {
    COL_CURSOR_ACTIVE = 0x9bc8ff, /* EPASS_COL_ACCENT */
    COL_CURSOR_HOLD   = 0xf4b942, /* EPASS_COL_WARN   */
    COL_CURSOR_WAIT   = 0x8c96a6, /* EPASS_COL_MUTED  */
    COL_CURSOR_LOCK   = 0xffffff, /* EPASS_COL_TEXT   */
};

static float clampf(float v, float lo, float hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

static float apply_deadzone(float deg, float dz)
{
    if (fabsf(deg) <= dz)
        return 0.0f;
    return deg > 0.0f ? deg - dz : deg + dz;
}

static float dist2d(float x0, float y0, float x1, float y1)
{
    float dx = x1 - x0;
    float dy = y1 - y0;
    return sqrtf(dx * dx + dy * dy);
}

static int elapsed_ge(uint32_t now, uint32_t target)
{
    return (int32_t)(now - target) >= 0;
}

void epass_imu_cursor_default_config(epass_imu_cursor_config_t *cfg,
                                     int width, int height)
{
    if (!cfg)
        return;
    *cfg = (epass_imu_cursor_config_t){
        .width = width > 0 ? width : 360,
        .height = height > 0 ? height : 640,
        .range_deg = 18.0f,
        .deadzone_deg = 2.0f,
        .smooth_min_alpha = 0.14f,
        .smooth_max_alpha = 0.55f,
        .key_hold_ms = 600u,
        .wake_dist_px = 32.0f,
        .wake_gyro_dps = 45.0f,
        .wake_gyro_ms = 90u,
        .click_lock_ms = 80u,
        .idle_hide_ms = 4000u,
        .hysteresis_px = 8,
    };
}

void epass_imu_cursor_init(epass_imu_cursor_t *c,
                           const epass_imu_cursor_config_t *cfg)
{
    if (!c)
        return;
    /* Copy cfg before memset so callers passing &c->cfg keep their config. */
    epass_imu_cursor_config_t saved_cfg = {0};
    bool has_cfg = (cfg != NULL);
    if (has_cfg)
        saved_cfg = *cfg;
    memset(c, 0, sizeof(*c));
    if (has_cfg)
        c->cfg = saved_cfg;
    else
        epass_imu_cursor_default_config(&c->cfg, 360, 640);
    c->fx = (float)c->cfg.width * 0.5f;
    c->fy = (float)c->cfg.height * 0.5f;
    c->x = c->cfg.width / 2;
    c->y = c->cfg.height / 2;
    c->anchor_x = c->last_motion_x = c->fx;
    c->anchor_y = c->last_motion_y = c->fy;
    c->state = c->prev_state = IMU_CURSOR_WAIT;
    c->initialized = true;
}

void epass_imu_cursor_set_enabled(epass_imu_cursor_t *c, bool enabled)
{
    if (!c)
        return;
    c->enabled = enabled;
    if (!enabled) {
        c->visible = false;
        c->flick_active = false;
        c->state = IMU_CURSOR_WAIT;
    }
}

void epass_imu_cursor_notify_key_nav(epass_imu_cursor_t *c, uint32_t now_ms)
{
    if (!c || !c->enabled)
        return;
    c->prev_state = c->state;
    c->state = IMU_CURSOR_KEY_HOLD;
    c->hold_until_ms = now_ms + c->cfg.key_hold_ms;
    c->anchor_x = c->fx;
    c->anchor_y = c->fy;
    c->last_motion_x = c->fx;
    c->last_motion_y = c->fy;
    c->last_move_ms = now_ms;
    c->flick_active = false;
    /* Keep pointer visible during KEY_HOLD so user sees it yield smoothly. */
    c->visible = true;
}

void epass_imu_cursor_notify_confirm(epass_imu_cursor_t *c, uint32_t now_ms)
{
    if (!c || !c->enabled || !c->visible)
        return;
    c->prev_state = c->state;
    c->state = IMU_CURSOR_CLICK_LOCK;
    c->click_until_ms = now_ms + c->cfg.click_lock_ms;
    c->last_move_ms = now_ms;
}

bool epass_imu_cursor_update(epass_imu_cursor_t *c,
                             float tilt_x_deg, float tilt_y_deg,
                             float gyro_dps, float dt_s, uint32_t now_ms)
{
    if (!c || !c->enabled)
        return false;
    if (!c->initialized)
        epass_imu_cursor_init(c, &c->cfg);

    int old_x = c->x, old_y = c->y;
    bool old_vis = c->visible;
    epass_imu_cursor_state_t old_state = c->state;

    if (c->state == IMU_CURSOR_CLICK_LOCK) {
        if (!elapsed_ge(now_ms, c->click_until_ms))
            return false;
        c->state = (c->prev_state == IMU_CURSOR_ACTIVE)
                       ? IMU_CURSOR_ACTIVE : IMU_CURSOR_WAIT;
    }

    float span = c->cfg.range_deg - c->cfg.deadzone_deg;
    if (span < 1.0f)
        span = 1.0f;
    float nx = clampf(apply_deadzone(tilt_x_deg, c->cfg.deadzone_deg) / span, -1.0f, 1.0f);
    float ny = clampf(apply_deadzone(tilt_y_deg, c->cfg.deadzone_deg) / span, -1.0f, 1.0f);
    float target_x = (nx * 0.5f + 0.5f) * (float)(c->cfg.width - 1);
    float target_y = (ny * 0.5f + 0.5f) * (float)(c->cfg.height - 1);

    /* Adaptive One-Euro-style low-pass: steady when still, snappy when tilting. */
    float speed = clampf(gyro_dps / 60.0f, 0.0f, 1.0f);
    float alpha = c->cfg.smooth_min_alpha +
                  (c->cfg.smooth_max_alpha - c->cfg.smooth_min_alpha) * speed;
    if (dt_s > 0.0f && dt_s < 0.25f) {
        float scale = dt_s / 0.016f;
        alpha = 1.0f - powf(1.0f - clampf(alpha, 0.01f, 0.99f), scale);
    }
    c->fx += (target_x - c->fx) * alpha;
    c->fy += (target_y - c->fy) * alpha;
    c->x = (int)(c->fx + 0.5f);
    c->y = (int)(c->fy + 0.5f);

    float move_since_idle = dist2d(c->fx, c->fy, c->last_motion_x, c->last_motion_y);
    if (move_since_idle >= 3.0f || gyro_dps >= 12.0f) {
        c->last_motion_x = c->fx;
        c->last_motion_y = c->fy;
        c->last_move_ms = now_ms;
        if (!c->visible && (move_since_idle >= 6.0f || gyro_dps >= 18.0f))
            c->visible = true;
    }

    if (c->state == IMU_CURSOR_KEY_HOLD) {
        if (elapsed_ge(now_ms, c->hold_until_ms)) {
            c->state = IMU_CURSOR_WAIT;
            c->anchor_x = c->fx;
            c->anchor_y = c->fy;
            c->flick_active = false;
        }
    } else if (c->state == IMU_CURSOR_WAIT) {
        float moved = dist2d(c->fx, c->fy, c->anchor_x, c->anchor_y);
        bool flick_ready = false;
        if (gyro_dps >= c->cfg.wake_gyro_dps) {
            if (!c->flick_active) {
                c->flick_active = true;
                c->flick_start_ms = now_ms;
            } else if (now_ms - c->flick_start_ms >= c->cfg.wake_gyro_ms) {
                flick_ready = true;
            }
        } else {
            c->flick_active = false;
        }
        if (moved >= c->cfg.wake_dist_px || flick_ready) {
            c->state = IMU_CURSOR_ACTIVE;
            c->visible = true;
            c->last_move_ms = now_ms;
            c->flick_active = false;
        }
    }

    if (c->visible && c->cfg.idle_hide_ms > 0u &&
        c->state != IMU_CURSOR_KEY_HOLD &&
        now_ms - c->last_move_ms >= c->cfg.idle_hide_ms) {
        c->visible = false;
        if (c->state == IMU_CURSOR_ACTIVE) {
            c->state = IMU_CURSOR_WAIT;
            c->anchor_x = c->fx;
            c->anchor_y = c->fy;
        }
    }

    return old_x != c->x || old_y != c->y || old_vis != c->visible || old_state != c->state;
}

static bool point_in_rect(int x, int y, const epass_imu_rect_t *r, int pad)
{
    return x >= r->x - pad && x < r->x + r->w + pad &&
           y >= r->y - pad && y < r->y + r->h + pad;
}

int epass_imu_cursor_hit_test(const epass_imu_cursor_t *c,
                              const epass_imu_rect_t *rects, size_t count,
                              int current_focus)
{
    if (!c || !rects || !count || !c->enabled || !c->visible ||
        c->state != IMU_CURSOR_ACTIVE)
        return current_focus;
    if (current_focus >= 0 && (size_t)current_focus < count &&
        point_in_rect(c->x, c->y, &rects[current_focus], c->cfg.hysteresis_px))
        return current_focus;
    for (size_t i = 0; i < count; ++i) {
        if (point_in_rect(c->x, c->y, &rects[i], 0))
            return (int)i;
    }
    return current_focus;
}

uint32_t epass_imu_cursor_color(epass_imu_cursor_state_t state)
{
    switch (state) {
    case IMU_CURSOR_ACTIVE:     return COL_CURSOR_ACTIVE;
    case IMU_CURSOR_KEY_HOLD:   return COL_CURSOR_HOLD;
    case IMU_CURSOR_CLICK_LOCK: return COL_CURSOR_LOCK;
    case IMU_CURSOR_WAIT:
    default:                    return COL_CURSOR_WAIT;
    }
}

bool epass_imu_cursor_has_center_dot(epass_imu_cursor_state_t state)
{
    return state == IMU_CURSOR_ACTIVE || state == IMU_CURSOR_CLICK_LOCK;
}

int epass_imu_cursor_arm_len(epass_imu_cursor_state_t state)
{
    return state == IMU_CURSOR_WAIT ? 4 : 6;
}

static uint16_t to_rgb565(uint32_t rgb)
{
    return (uint16_t)(((rgb >> 8) & 0xf800u) | ((rgb >> 5) & 0x07e0u) |
                      ((rgb >> 3) & 0x001fu));
}

static void put_px(uint16_t *pixels, int fb_w, int fb_h, int pitch_bytes,
                   int x, int y, uint16_t color)
{
    if (x < 0 || y < 0 || x >= fb_w || y >= fb_h)
        return;
    uint16_t *row = (uint16_t *)((uint8_t *)pixels + (size_t)y * (size_t)pitch_bytes);
    row[x] = color;
}

void epass_imu_cursor_draw_rgb565(uint16_t *pixels, int fb_w, int fb_h,
                                  int pitch_bytes,
                                  const epass_imu_cursor_t *c)
{
    if (!pixels || !c || !c->visible || fb_w <= 0 || fb_h <= 0)
        return;
    const uint16_t fg = to_rgb565(epass_imu_cursor_color(c->state));
    const uint16_t bg = 0x0000u;
    const int gap = 2;
    const int arm = epass_imu_cursor_arm_len(c->state);
    const int cx = c->x, cy = c->y;

    /* 1px dark shadow halo for high contrast on both light and dark UIs. */
    for (int d = gap; d < gap + arm; ++d) {
        put_px(pixels, fb_w, fb_h, pitch_bytes, cx - d, cy - 1, bg);
        put_px(pixels, fb_w, fb_h, pitch_bytes, cx - d, cy + 1, bg);
        put_px(pixels, fb_w, fb_h, pitch_bytes, cx + d, cy - 1, bg);
        put_px(pixels, fb_w, fb_h, pitch_bytes, cx + d, cy + 1, bg);
        put_px(pixels, fb_w, fb_h, pitch_bytes, cx - 1, cy - d, bg);
        put_px(pixels, fb_w, fb_h, pitch_bytes, cx + 1, cy - d, bg);
        put_px(pixels, fb_w, fb_h, pitch_bytes, cx - 1, cy + d, bg);
        put_px(pixels, fb_w, fb_h, pitch_bytes, cx + 1, cy + d, bg);
    }
    /* Crisp 4-arm crosshair with open center gap. */
    for (int d = gap; d < gap + arm; ++d) {
        put_px(pixels, fb_w, fb_h, pitch_bytes, cx - d, cy, fg);
        put_px(pixels, fb_w, fb_h, pitch_bytes, cx + d, cy, fg);
        put_px(pixels, fb_w, fb_h, pitch_bytes, cx, cy - d, fg);
        put_px(pixels, fb_w, fb_h, pitch_bytes, cx, cy + d, fg);
    }
    if (epass_imu_cursor_has_center_dot(c->state))
        put_px(pixels, fb_w, fb_h, pitch_bytes, cx, cy, fg);
}
