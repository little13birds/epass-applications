#include "attitude.h"
#include "epass_imu_cursor.h"
#include "imu_cal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        ++failures; \
    } \
} while (0)

static void test_cal_persistence(void)
{
    const char *path = "test_passport_imu_cal.tmp";
    epass_imu_cal_t saved = {
        .gyro_bias = {0.0123f, -0.0045f, 0.0078f},
        .valid = true,
        .cursor_enabled = true,
        .samples = 32u,
    };
    CHECK(epass_imu_cal_save_path(&saved, path));

    epass_imu_cal_t loaded;
    epass_imu_cal_default(&loaded);
    CHECK(epass_imu_cal_load_path(&loaded, path));
    CHECK(loaded.valid && loaded.cursor_enabled && loaded.samples == 32u);
    CHECK(fabsf(loaded.gyro_bias.x - saved.gyro_bias.x) < 1e-5f);
    CHECK(fabsf(loaded.gyro_bias.y - saved.gyro_bias.y) < 1e-5f);
    CHECK(fabsf(loaded.gyro_bias.z - saved.gyro_bias.z) < 1e-5f);

    /* Reject out-of-range bias on save. */
    epass_imu_cal_t bad = saved;
    bad.gyro_bias.x = 5.0f;
    CHECK(!epass_imu_cal_save_path(&bad, path));
    remove(path);

    /* Immediate tracking using saved bias. */
    attitude_t att;
    vec3_t g = {0.0f, 0.0f, 9.80665f};
    attitude_init_with_bias(&att, saved.gyro_bias, g);
    CHECK(att.ready);
    CHECK(fabsf(att.bias.x - saved.gyro_bias.x) < 1e-6f);

    /* Silent stationary ZUPT bias tracking nudges bias toward true reading. */
    vec3_t drifted_gyro = {saved.gyro_bias.x + 0.02f, saved.gyro_bias.y, saved.gyro_bias.z};
    bool updated = false;
    for (int i = 0; i < 80; ++i)
        updated |= attitude_track_bias(&att, g, drifted_gyro, 0.02f);
    CHECK(updated);
    CHECK(att.bias.x > saved.gyro_bias.x);
}

static void test_cursor_state_machine(void)
{
    epass_imu_cursor_config_t cfg;
    epass_imu_cursor_default_config(&cfg, 360, 640);
    epass_imu_cursor_t c;
    epass_imu_cursor_init(&c, &cfg);
    epass_imu_cursor_set_enabled(&c, true);

    /* Large tilt wakes WAIT -> ACTIVE and makes crosshair visible. */
    for (uint32_t t = 0; t <= 400; t += 16)
        epass_imu_cursor_update(&c, 12.0f, 0.0f, 20.0f, 0.016f, t);
    CHECK(c.visible && c.state == IMU_CURSOR_ACTIVE);
    CHECK(epass_imu_cursor_color(c.state) == 0x9bc8ff);
    CHECK(epass_imu_cursor_has_center_dot(c.state));

    /* Hit test with hysteresis. */
    const epass_imu_rect_t rects[2] = {
        {20, 200, 140, 140},
        {200, 200, 140, 140},
    };
    c.x = 220;
    c.y = 260;
    CHECK(epass_imu_cursor_hit_test(&c, rects, 2, 0) == 1);
    c.x = 195; /* inside 8px hysteresis margin of rect 1 */
    CHECK(epass_imu_cursor_hit_test(&c, rects, 2, 1) == 1);

    /* KEY1/2 enters KEY_HOLD (amber, hollow), pointer stays visible, cannot steal focus. */
    epass_imu_cursor_notify_key_nav(&c, 1000);
    CHECK(c.visible && c.state == IMU_CURSOR_KEY_HOLD);
    CHECK(epass_imu_cursor_color(c.state) == 0xf4b942);
    CHECK(!epass_imu_cursor_has_center_dot(c.state));
    CHECK(epass_imu_cursor_hit_test(&c, rects, 2, 0) == 0);

    /* After hold expires with no motion, transitions to WAIT (does NOT snap focus back!). */
    for (uint32_t t = 1016; t <= 1700; t += 16)
        epass_imu_cursor_update(&c, 12.0f, 0.0f, 0.0f, 0.016f, t);
    CHECK(c.state == IMU_CURSOR_WAIT);
    CHECK(epass_imu_cursor_hit_test(&c, rects, 2, 0) == 0);
    CHECK(epass_imu_cursor_arm_len(c.state) == 4);

    /* Wrist flick (gyro >= 45 dps for >= 90 ms) reclaims ACTIVE. */
    for (uint32_t t = 1716; t <= 1900; t += 16)
        epass_imu_cursor_update(&c, 0.0f, 0.0f, 60.0f, 0.016f, t);
    CHECK(c.state == IMU_CURSOR_ACTIVE);

    /* KEY3 press enters CLICK_LOCK (white flash crosshair) then restores ACTIVE. */
    epass_imu_cursor_notify_confirm(&c, 2000);
    CHECK(c.state == IMU_CURSOR_CLICK_LOCK);
    CHECK(epass_imu_cursor_color(c.state) == 0xffffff);
    CHECK(!epass_imu_cursor_update(&c, 0.0f, 0.0f, 0.0f, 0.016f, 2040));
    CHECK(epass_imu_cursor_update(&c, 0.0f, 0.0f, 0.0f, 0.016f, 2100));
    CHECK(c.state == IMU_CURSOR_ACTIVE);

    /* Auto-hide after 4 s stillness. */
    for (uint32_t t = 2200; t <= 6500; t += 100)
        epass_imu_cursor_update(&c, 0.0f, 0.0f, 0.0f, 0.016f, t);
    CHECK(!c.visible && c.state == IMU_CURSOR_WAIT);

    /* Direct RGB565 crosshair draw writes non-zero foreground + halo pixels. */
    static uint16_t fb[360 * 640];
    memset(fb, 0x11, sizeof(fb));
    c.visible = true;
    c.state = IMU_CURSOR_ACTIVE;
    c.x = 180;
    c.y = 320;
    epass_imu_cursor_draw_rgb565(fb, 360, 640, 360 * 2, &c);
    CHECK(fb[320 * 360 + 180] != 0x1111u); /* center dot */
    CHECK(fb[320 * 360 + 183] != 0x1111u); /* right arm */
    CHECK(fb[319 * 360 + 183] == 0x0000u); /* dark halo */

    /* Regression: self-aliased init (&c->cfg) must preserve cfg and recenter. */
    epass_imu_cursor_init(&c, &c.cfg);
    CHECK(c.cfg.width == 360 && c.cfg.height == 640);
    CHECK(c.cfg.smooth_min_alpha > 0.0f && c.cfg.idle_hide_ms == 4000u);
    CHECK(c.x == 180 && c.y == 320);
    epass_imu_cursor_set_enabled(&c, true);
    c.visible = true;
    c.state = IMU_CURSOR_ACTIVE;
    CHECK(epass_imu_cursor_update(&c, 15.0f, 0.0f, 30.0f, 0.016f, 100));
    CHECK(c.x > 180);
}

int main(void)
{
    test_cal_persistence();
    test_cursor_state_machine();
    if (failures) {
        fprintf(stderr, "test_imu_cursor: %d failure(s)\n", failures);
        return EXIT_FAILURE;
    }
    printf("test_imu_cursor: PASS\n");
    return EXIT_SUCCESS;
}
