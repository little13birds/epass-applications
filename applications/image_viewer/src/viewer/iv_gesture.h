#pragma once

#include <stdbool.h>

/*
 * Vivado-schematic-style gesture state machine for IMU cursor mode:
 *   - KEY1 (Left):   4 diagonal zoom quadrants
 *                    SE = Box zoom, NW = Fit, NE = Zoom in 1.5x, SW = Zoom out /1.5x
 *   - KEY2 (Right):  4 cardinal quick quadrants
 *                    W = Prev image, E = Next image, N = Rotate 90 CW, S = 1:1 / Fit
 *   - KEY3 (Middle): Press & drag to pan viewport continuously
 *   - Deadzone:      Press+release without meaningful drag stays a no-op
 *                    (reserved for future click actions like color pick/loupe).
 * During any active drag, anchor_x/anchor_y remain fixed so the UI draws
 * origin coordinate lines for unambiguous spatial feedback.
 */
typedef enum {
    IV_DRAG_NONE = 0,
    IV_DRAG_ZOOM,   /* KEY1 */
    IV_DRAG_QUICK,  /* KEY2 */
    IV_DRAG_PAN,    /* KEY3 */
} iv_drag_kind_t;

typedef enum {
    IV_ACT_NONE = 0,
    IV_ACT_BOX_ZOOM,
    IV_ACT_FIT,
    IV_ACT_ZOOM_IN,
    IV_ACT_ZOOM_OUT,
    IV_ACT_PREV_IMG,
    IV_ACT_NEXT_IMG,
    IV_ACT_ROTATE_CW,
    IV_ACT_TOGGLE_1TO1,
    IV_ACT_PAN,
} iv_gesture_action_t;

typedef struct {
    iv_drag_kind_t drag;
    int anchor_x, anchor_y;
    int cur_x, cur_y;
    int prev_x, prev_y;
    int deadzone_px;
    int pan_deadzone_px;
    bool pan_moved;
} iv_gesture_t;

typedef struct {
    iv_gesture_action_t action;
    int x0, y0, x1, y1; /* anchor and release points (for box zoom / zoom pivot) */
    int pan_dx, pan_dy; /* per-frame delta when action == IV_ACT_PAN */
} iv_gesture_result_t;

void iv_gesture_init(iv_gesture_t *g);
void iv_gesture_cancel(iv_gesture_t *g);
void iv_gesture_begin(iv_gesture_t *g, iv_drag_kind_t kind, int x, int y);
/* Call while moving in cursor mode. Populates pan_dx/pan_dy for IV_DRAG_PAN. */
iv_gesture_result_t iv_gesture_move(iv_gesture_t *g, int x, int y);
/* Call on key release. Returns final discrete action (or IV_ACT_NONE in deadzone). */
iv_gesture_result_t iv_gesture_end(iv_gesture_t *g, int x, int y);
iv_gesture_action_t iv_gesture_preview(const iv_gesture_t *g);
const char *iv_gesture_action_label(iv_gesture_action_t action, bool zh);
bool iv_gesture_show_box(const iv_gesture_t *g);
