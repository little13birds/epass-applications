#include "iv_gesture.h"

#include <stdlib.h>
#include <string.h>

void iv_gesture_init(iv_gesture_t *g)
{
    if (!g)
        return;
    memset(g, 0, sizeof(*g));
    g->deadzone_px = 22;
    g->pan_deadzone_px = 4;
}

void iv_gesture_cancel(iv_gesture_t *g)
{
    if (!g)
        return;
    g->drag = IV_DRAG_NONE;
    g->pan_moved = false;
}

void iv_gesture_begin(iv_gesture_t *g, iv_drag_kind_t kind, int x, int y)
{
    if (!g)
        return;
    g->drag = kind;
    g->anchor_x = g->cur_x = g->prev_x = x;
    g->anchor_y = g->cur_y = g->prev_y = y;
    g->pan_moved = false;
}

static iv_gesture_action_t classify_drag(const iv_gesture_t *g, int x, int y)
{
    int dx = x - g->anchor_x;
    int dy = y - g->anchor_y;
    int adx = abs(dx);
    int ady = abs(dy);

    if (g->drag == IV_DRAG_PAN) {
        if (!g->pan_moved && adx < g->pan_deadzone_px && ady < g->pan_deadzone_px)
            return IV_ACT_NONE;
        return IV_ACT_PAN;
    }
    if (adx < g->deadzone_px && ady < g->deadzone_px)
        return IV_ACT_NONE;

    if (g->drag == IV_DRAG_ZOOM) {
        if (dx >= 0 && dy >= 0)
            return IV_ACT_BOX_ZOOM; /* SE */
        if (dx < 0 && dy < 0)
            return IV_ACT_FIT;      /* NW */
        if (dx >= 0 && dy < 0)
            return IV_ACT_ZOOM_IN;  /* NE */
        return IV_ACT_ZOOM_OUT;     /* SW */
    }
    if (g->drag == IV_DRAG_QUICK) {
        if (adx >= ady)
            return dx < 0 ? IV_ACT_PREV_IMG : IV_ACT_NEXT_IMG;
        return dy < 0 ? IV_ACT_ROTATE_CW : IV_ACT_TOGGLE_1TO1;
    }
    return IV_ACT_NONE;
}

iv_gesture_result_t iv_gesture_move(iv_gesture_t *g, int x, int y)
{
    iv_gesture_result_t r = {0};
    if (!g || g->drag == IV_DRAG_NONE)
        return r;
    g->prev_x = g->cur_x;
    g->prev_y = g->cur_y;
    g->cur_x = x;
    g->cur_y = y;
    r.x0 = g->anchor_x;
    r.y0 = g->anchor_y;
    r.x1 = x;
    r.y1 = y;
    if (g->drag == IV_DRAG_PAN) {
        int adx = abs(x - g->anchor_x);
        int ady = abs(y - g->anchor_y);
        if (!g->pan_moved && (adx >= g->pan_deadzone_px || ady >= g->pan_deadzone_px))
            g->pan_moved = true;
        if (g->pan_moved) {
            r.action = IV_ACT_PAN;
            r.pan_dx = x - g->prev_x;
            r.pan_dy = y - g->prev_y;
        }
    } else {
        r.action = classify_drag(g, x, y);
    }
    return r;
}

iv_gesture_result_t iv_gesture_end(iv_gesture_t *g, int x, int y)
{
    iv_gesture_result_t r = {0};
    if (!g || g->drag == IV_DRAG_NONE)
        return r;
    g->cur_x = x;
    g->cur_y = y;
    r.x0 = g->anchor_x;
    r.y0 = g->anchor_y;
    r.x1 = x;
    r.y1 = y;
    if (g->drag != IV_DRAG_PAN)
        r.action = classify_drag(g, x, y);
    iv_gesture_cancel(g);
    return r;
}

iv_gesture_action_t iv_gesture_preview(const iv_gesture_t *g)
{
    if (!g || g->drag == IV_DRAG_NONE)
        return IV_ACT_NONE;
    return classify_drag(g, g->cur_x, g->cur_y);
}

bool iv_gesture_show_box(const iv_gesture_t *g)
{
    return g && g->drag == IV_DRAG_ZOOM &&
           classify_drag(g, g->cur_x, g->cur_y) == IV_ACT_BOX_ZOOM;
}

const char *iv_gesture_action_label(iv_gesture_action_t action, bool zh)
{
    switch (action) {
    case IV_ACT_BOX_ZOOM:    return zh ? "框选放大" : "BOX ZOOM";
    case IV_ACT_FIT:         return zh ? "复原 Fit" : "FIT";
    case IV_ACT_ZOOM_IN:     return zh ? "放大 x1.5" : "ZOOM +";
    case IV_ACT_ZOOM_OUT:    return zh ? "缩小 /1.5" : "ZOOM -";
    case IV_ACT_PREV_IMG:    return zh ? "上一张" : "PREV";
    case IV_ACT_NEXT_IMG:    return zh ? "下一张" : "NEXT";
    case IV_ACT_ROTATE_CW:   return zh ? "旋转 90°" : "ROTATE";
    case IV_ACT_TOGGLE_1TO1: return zh ? "1:1 / Fit" : "1:1 / FIT";
    case IV_ACT_PAN:         return zh ? "拖动视图" : "PAN";
    case IV_ACT_NONE:
    default:                 return zh ? "死区(无操作)" : "DEADZONE";
    }
}
