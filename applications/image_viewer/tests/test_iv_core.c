#include "iv_gesture.h"
#include "iv_view.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static int failures;
#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        ++failures; \
    } \
} while (0)

static void test_view(void)
{
    iv_view_t v;
    iv_view_init(&v, 360, 640);
    iv_view_set_image(&v, 3000, 4000);
    CHECK(fabsf(v.zoom - 1.0f) < 1e-4f);
    int x, y, w, h;
    iv_view_screen_rect(&v, &x, &y, &w, &h);
    CHECK(w <= 360 && h <= 640 && (w == 360 || h == 640));

    CHECK(iv_view_zoom_box(&v, 100, 200, 220, 400));
    CHECK(v.zoom > 1.5f);

    iv_view_rotate_cw(&v);
    CHECK(v.rot_deg == 90);
    CHECK(fabsf(v.zoom - 1.0f) < 1e-4f);
    int ew, eh;
    iv_view_oriented_size(&v, &ew, &eh);
    CHECK(ew == 4000 && eh == 3000);

    iv_view_toggle_1to1(&v, 180.0f, 320.0f);
    CHECK(fabsf(iv_view_abs_scale(&v) - 1.0f) < 0.05f);
    iv_view_toggle_1to1(&v, 180.0f, 320.0f);
    CHECK(fabsf(v.zoom - 1.0f) < 1e-4f);

    /* Downsampled large image: 1:1 targets backing buffer pixels (no blurry 4x upscale). */
    iv_view_set_image_ex(&v, 2932, 4096, 733, 1024);
    CHECK(!iv_view_can_pan(&v));
    iv_view_toggle_1to1(&v, 180.0f, 320.0f);
    CHECK(fabsf(iv_view_buffer_scale(&v) - 1.0f) < 0.02f);
    CHECK(fabsf(v.zoom - (0.25f / v.fit_scale)) < 0.05f);
    CHECK(iv_view_can_pan(&v));
    /* Relative tolerance: slightly perturbed zoom still toggles cleanly back to Fit. */
    v.zoom *= 1.012f;
    iv_view_toggle_1to1(&v, 180.0f, 320.0f);
    CHECK(fabsf(v.zoom - 1.0f) < 1e-4f);

    /* Small image (< screen): Fit stretches to 1.8x, 1:1 shrinks back to true 200x200. */
    iv_view_set_image_ex(&v, 200, 200, 200, 200);
    CHECK(fabsf(v.fit_scale - 1.8f) < 1e-4f);
    CHECK(!iv_view_can_pan(&v));
    iv_view_toggle_1to1(&v, 180.0f, 320.0f);
    CHECK(fabsf(iv_view_abs_scale(&v) - 1.0f) < 0.01f);
    CHECK(fabsf(v.zoom - (1.0f / 1.8f)) < 0.01f);
    iv_view_toggle_1to1(&v, 180.0f, 320.0f);
    CHECK(fabsf(v.zoom - 1.0f) < 1e-4f);

    /* Huge un-downsampled panorama: max_zoom caps at 24x, second toggle MUST return to Fit. */
    iv_view_set_image_ex(&v, 360, 20000, 360, 20000);
    iv_view_toggle_1to1(&v, 180.0f, 320.0f);
    CHECK(fabsf(v.zoom - v.max_zoom) < 1e-4f);
    iv_view_toggle_1to1(&v, 180.0f, 320.0f);
    CHECK(fabsf(v.zoom - 1.0f) < 1e-4f);
}

static void test_gestures(void)
{
    iv_gesture_t g;
    iv_gesture_init(&g);

    /* Deadzone stays a no-op. */
    iv_gesture_begin(&g, IV_DRAG_ZOOM, 180, 320);
    CHECK(iv_gesture_preview(&g) == IV_ACT_NONE);
    iv_gesture_result_t r = iv_gesture_end(&g, 190, 330);
    CHECK(r.action == IV_ACT_NONE);

    /* KEY1 diagonal quadrants. */
    iv_gesture_begin(&g, IV_DRAG_ZOOM, 100, 100);
    iv_gesture_move(&g, 200, 240);
    CHECK(iv_gesture_show_box(&g));
    CHECK(iv_gesture_end(&g, 200, 240).action == IV_ACT_BOX_ZOOM);

    iv_gesture_begin(&g, IV_DRAG_ZOOM, 200, 200);
    CHECK(iv_gesture_end(&g, 120, 120).action == IV_ACT_FIT);

    iv_gesture_begin(&g, IV_DRAG_ZOOM, 180, 300);
    CHECK(iv_gesture_end(&g, 260, 220).action == IV_ACT_ZOOM_IN);

    iv_gesture_begin(&g, IV_DRAG_ZOOM, 180, 300);
    CHECK(iv_gesture_end(&g, 100, 380).action == IV_ACT_ZOOM_OUT);

    /* KEY2 cardinal quick quadrants. */
    iv_gesture_begin(&g, IV_DRAG_QUICK, 180, 320);
    CHECK(iv_gesture_end(&g, 100, 325).action == IV_ACT_PREV_IMG);
    iv_gesture_begin(&g, IV_DRAG_QUICK, 180, 320);
    CHECK(iv_gesture_end(&g, 260, 325).action == IV_ACT_NEXT_IMG);
    iv_gesture_begin(&g, IV_DRAG_QUICK, 180, 320);
    CHECK(iv_gesture_end(&g, 182, 240).action == IV_ACT_ROTATE_CW);
    iv_gesture_begin(&g, IV_DRAG_QUICK, 180, 320);
    CHECK(iv_gesture_end(&g, 182, 400).action == IV_ACT_TOGGLE_1TO1);

    /* KEY3 pan drag. */
    iv_gesture_begin(&g, IV_DRAG_PAN, 180, 320);
    CHECK(iv_gesture_move(&g, 181, 321).action == IV_ACT_NONE);
    iv_gesture_result_t p = iv_gesture_move(&g, 210, 350);
    CHECK(p.action == IV_ACT_PAN && p.pan_dx == 29 && p.pan_dy == 29);
    CHECK(iv_gesture_end(&g, 210, 350).action == IV_ACT_NONE);
}

int main(void)
{
    test_view();
    test_gestures();
    if (failures) {
        fprintf(stderr, "test_iv_core: %d failure(s)\n", failures);
        return EXIT_FAILURE;
    }
    printf("test_iv_core: PASS\n");
    return EXIT_SUCCESS;
}
