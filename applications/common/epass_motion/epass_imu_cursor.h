#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Lightweight, LVGL-free crosshair cursor driven by relative IMU tilt.
 * Coexists with physical KEY1/2/3/4:
 *   - ACTIVE:     IMU owns hover focus (accent blue crosshair + center dot).
 *   - KEY_HOLD:   Hard guard window after KEY1/2 (hollow amber crosshair).
 *   - WAIT:       Guard expired; waits for larger displacement or gentle wrist
 *                 flick before reclaiming focus (compact muted hollow crosshair).
 *   - CLICK_LOCK: Brief freeze when KEY3 is pressed (white flash crosshair).
 * After idle_hide_ms without meaningful motion, visible becomes false so the
 * overlay incurs zero redraw cost until moved again.
 */
typedef enum {
    IMU_CURSOR_ACTIVE = 0,
    IMU_CURSOR_KEY_HOLD,
    IMU_CURSOR_WAIT,
    IMU_CURSOR_CLICK_LOCK,
} epass_imu_cursor_state_t;

enum {
    IMU_CURSOR_BOX_SIZE = 17, /* 17x17 px tiny dirty rect */
    IMU_CURSOR_HALF = 8,
};

typedef struct {
    int x, y, w, h;
} epass_imu_rect_t;

typedef struct {
    int width;
    int height;
    float range_deg;
    float deadzone_deg;
    float smooth_min_alpha;
    float smooth_max_alpha;
    uint32_t key_hold_ms;
    float wake_dist_px;
    float wake_gyro_dps;
    uint32_t wake_gyro_ms;
    uint32_t click_lock_ms;
    uint32_t idle_hide_ms;
    int hysteresis_px;
} epass_imu_cursor_config_t;

typedef struct {
    epass_imu_cursor_config_t cfg;
    epass_imu_cursor_state_t state;
    epass_imu_cursor_state_t prev_state;
    bool enabled;
    bool visible;
    bool initialized;
    float fx, fy;
    int x, y;
    float anchor_x, anchor_y;
    float last_motion_x, last_motion_y;
    uint32_t hold_until_ms;
    uint32_t click_until_ms;
    uint32_t last_move_ms;
    uint32_t flick_start_ms;
    bool flick_active;
} epass_imu_cursor_t;

void epass_imu_cursor_default_config(epass_imu_cursor_config_t *cfg,
                                     int width, int height);
void epass_imu_cursor_init(epass_imu_cursor_t *c,
                           const epass_imu_cursor_config_t *cfg);
void epass_imu_cursor_set_enabled(epass_imu_cursor_t *c, bool enabled);
void epass_imu_cursor_notify_key_nav(epass_imu_cursor_t *c, uint32_t now_ms);
void epass_imu_cursor_notify_confirm(epass_imu_cursor_t *c, uint32_t now_ms);

/* Returns true when visible state, integer position, or visual state changed. */
bool epass_imu_cursor_update(epass_imu_cursor_t *c,
                             float tilt_x_deg, float tilt_y_deg,
                             float gyro_dps, float dt_s, uint32_t now_ms);

/* Returns current_focus when IMU does not own focus or when still inside the
 * hysteresis margin around the currently focused rectangle. */
int epass_imu_cursor_hit_test(const epass_imu_cursor_t *c,
                              const epass_imu_rect_t *rects, size_t count,
                              int current_focus);

uint32_t epass_imu_cursor_color(epass_imu_cursor_state_t state);
bool epass_imu_cursor_has_center_dot(epass_imu_cursor_state_t state);
int epass_imu_cursor_arm_len(epass_imu_cursor_state_t state);

/* Direct RGB565 crosshair draw (1px dark halo for contrast, ~17x17 px). */
void epass_imu_cursor_draw_rgb565(uint16_t *pixels, int fb_w, int fb_h,
                                  int pitch_bytes,
                                  const epass_imu_cursor_t *c);
