#pragma once

#include "epass_imu_cursor.h"

#include <lvgl.h>

/*
 * Header-only LVGL overlay rendering a tiny 17x17 crosshair on lv_layer_top().
 * No background fill or full-screen canvas; moves only when integer coordinates
 * change and hides completely during idle stillness.
 */
typedef struct {
    lv_obj_t *obj;
    epass_imu_cursor_state_t shown_state;
    int shown_x, shown_y;
    bool shown_visible;
} epass_imu_cursor_lvgl_t;

static inline void epass_imu_cursor_lvgl_draw(lv_event_t *event)
{
    epass_imu_cursor_lvgl_t *ov = lv_event_get_user_data(event);
    lv_layer_t *layer = lv_event_get_layer(event);
    lv_area_t coords;
    lv_obj_get_coords(ov->obj, &coords);
    int cx = coords.x1 + IMU_CURSOR_HALF;
    int cy = coords.y1 + IMU_CURSOR_HALF;
    int gap = 2;
    int arm = epass_imu_cursor_arm_len(ov->shown_state);

    lv_draw_rect_dsc_t shadow;
    lv_draw_rect_dsc_init(&shadow);
    shadow.bg_color = lv_color_hex(0x000000);
    shadow.bg_opa = LV_OPA_70;

    lv_area_t s;
    s = (lv_area_t){cx - gap - arm, cy - 1, cx - gap, cy + 1};
    lv_draw_rect(layer, &shadow, &s);
    s = (lv_area_t){cx + gap, cy - 1, cx + gap + arm, cy + 1};
    lv_draw_rect(layer, &shadow, &s);
    s = (lv_area_t){cx - 1, cy - gap - arm, cx + 1, cy - gap};
    lv_draw_rect(layer, &shadow, &s);
    s = (lv_area_t){cx - 1, cy + gap, cx + 1, cy + gap + arm};
    lv_draw_rect(layer, &shadow, &s);

    lv_draw_rect_dsc_t fg;
    lv_draw_rect_dsc_init(&fg);
    fg.bg_color = lv_color_hex(epass_imu_cursor_color(ov->shown_state));
    fg.bg_opa = LV_OPA_COVER;

    lv_area_t r;
    r = (lv_area_t){cx - gap - arm, cy, cx - gap, cy};
    lv_draw_rect(layer, &fg, &r);
    r = (lv_area_t){cx + gap, cy, cx + gap + arm, cy};
    lv_draw_rect(layer, &fg, &r);
    r = (lv_area_t){cx, cy - gap - arm, cx, cy - gap};
    lv_draw_rect(layer, &fg, &r);
    r = (lv_area_t){cx, cy + gap, cx, cy + gap + arm};
    lv_draw_rect(layer, &fg, &r);

    if (epass_imu_cursor_has_center_dot(ov->shown_state)) {
        lv_area_t dot = {cx, cy, cx, cy};
        lv_draw_rect(layer, &fg, &dot);
    }
}

static inline void epass_imu_cursor_lvgl_init(epass_imu_cursor_lvgl_t *ov)
{
    if (!ov)
        return;
    ov->shown_state = IMU_CURSOR_WAIT;
    ov->shown_x = ov->shown_y = -1;
    ov->shown_visible = false;
    ov->obj = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(ov->obj);
    lv_obj_remove_flag(ov->obj, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(ov->obj, IMU_CURSOR_BOX_SIZE, IMU_CURSOR_BOX_SIZE);
    lv_obj_add_event_cb(ov->obj, epass_imu_cursor_lvgl_draw, LV_EVENT_DRAW_MAIN, ov);
    lv_obj_add_flag(ov->obj, LV_OBJ_FLAG_HIDDEN);
}

static inline void epass_imu_cursor_lvgl_sync(epass_imu_cursor_lvgl_t *ov,
                                              const epass_imu_cursor_t *c)
{
    if (!ov || !ov->obj || !c)
        return;
    if (c->visible != ov->shown_visible) {
        ov->shown_visible = c->visible;
        if (c->visible) {
            lv_obj_remove_flag(ov->obj, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(ov->obj);
        } else {
            lv_obj_add_flag(ov->obj, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (!c->visible)
        return;
    if (c->x != ov->shown_x || c->y != ov->shown_y) {
        ov->shown_x = c->x;
        ov->shown_y = c->y;
        lv_obj_set_pos(ov->obj, c->x - IMU_CURSOR_HALF, c->y - IMU_CURSOR_HALF);
    }
    if (c->state != ov->shown_state) {
        ov->shown_state = c->state;
        lv_obj_invalidate(ov->obj);
    }
}

static inline void epass_imu_cursor_lvgl_deinit(epass_imu_cursor_lvgl_t *ov)
{
    if (!ov)
        return;
    if (ov->obj) {
        lv_obj_delete(ov->obj);
        ov->obj = NULL;
    }
    ov->shown_visible = false;
}
