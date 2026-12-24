#include "attitude.h"
#include "epass_imu_cursor.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static const float DEG = 57.29577951f;
static const float RAD = 0.0174532925f;
static const float GRAV = 9.80665f;

static quat_t qmul(quat_t a, quat_t b)
{
    return (quat_t){
        a.w*b.w - a.x*b.x - a.y*b.y - a.z*b.z,
        a.w*b.x + a.x*b.w + a.y*b.z - a.z*b.y,
        a.w*b.y - a.x*b.z + a.y*b.w + a.z*b.x,
        a.w*b.z + a.x*b.y - a.y*b.x + a.z*b.w,
    };
}

static quat_t qaxis(float ax, float ay, float az, float deg)
{
    float h = deg * RAD * 0.5f;
    float s = sinf(h);
    float n = sqrtf(ax*ax + ay*ay + az*az);
    if (n < 1e-6f) return (quat_t){1, 0, 0, 0};
    return (quat_t){cosf(h), ax*s/n, ay*s/n, az*s/n};
}

/* Simulate true physical body-frame motion using sensor accel+gyro only. */
static void run_body_motion(attitude_t *att, quat_t q_init,
                            float bx, float by, float bz, float deg)
{
    attitude_reset(att);
    att->rotation = q_init;
    att->zero = quat_conjugate(q_init);
    att->ready = true;
    /* Feed steady gravity + zero gyro briefly? No, apply exact rigid body steps. */
    const int steps = 120;
    const float dt = 0.01f;
    float n = sqrtf(bx*bx + by*by + bz*bz);
    float rate = (deg * RAD) / (steps * dt);
    vec3_t w = {bx/n * rate, by/n * rate, bz/n * rate};
    quat_t q_true = q_init;
    for (int i = 0; i < steps; ++i) {
        q_true = qmul(q_true, qaxis(bx, by, bz, deg / steps));
        vec3_t accel = quat_rotate(quat_conjugate(q_true), (vec3_t){0, 0, GRAV});
        attitude_update(att, accel, w, dt);
    }
}

/* Compare old attitude_tilt(attitude_relative) vs new attitude_relative_cursor_deg
 * vs imu_cube LEVEL bubble for a sequence of pure body motions from arbitrary start pose. */
static int failures = 0;

static void check_case(const char *name, quat_t q_init,
                       float bx, float by, float bz, float deg,
                       float exp_dx_sign, float exp_dy_sign,
                       bool check_zero_xy)
{
    attitude_t att;
    run_body_motion(&att, q_init, bx, by, bz, deg);
    vec3_t old_t = attitude_tilt(attitude_relative(&att));
    float old_x = old_t.x, old_y = -old_t.y;
    vec3_t opt_a = attitude_relative_cursor_deg(&att);

    /* Feed flat LEVEL comparison only when starting flat. */
    vec3_t lvl = attitude_tilt(att.rotation);
    printf("%-36s | OLD(%+6.1f,%+6.1f) | A(%+6.1f,%+6.1f,tw=%+6.1f) | LVL(%+6.1f,%+6.1f)\n",
           name, old_x, old_y, opt_a.x, opt_a.y, opt_a.z, lvl.x, -lvl.y);

    if (check_zero_xy) {
        if (fabsf(opt_a.x) > 1.0f || fabsf(opt_a.y) > 1.0f) {
            fprintf(stderr, "  FAIL: expected ~0 XY, got (%.2f, %.2f)\n", opt_a.x, opt_a.y);
            failures++;
        }
    } else {
        if (exp_dx_sign != 0.0f && (opt_a.x * exp_dx_sign <= 5.0f)) {
            fprintf(stderr, "  FAIL: expected dx sign %+.0f, got %.2f\n", exp_dx_sign, opt_a.x);
            failures++;
        }
        if (exp_dy_sign != 0.0f && (opt_a.y * exp_dy_sign <= 5.0f)) {
            fprintf(stderr, "  FAIL: expected dy sign %+.0f, got %.2f\n", exp_dy_sign, opt_a.y);
            failures++;
        }
        if (exp_dx_sign == 0.0f && fabsf(opt_a.x) > 1.5f) {
            fprintf(stderr, "  FAIL: cross-axis leakage dx=%.2f\n", opt_a.x);
            failures++;
        }
        if (exp_dy_sign == 0.0f && fabsf(opt_a.y) > 1.5f) {
            fprintf(stderr, "  FAIL: cross-axis leakage dy=%.2f\n", opt_a.y);
            failures++;
        }
    }
}

/* Twist-then-tilt test: twist around screen normal (+Z) by 90 deg, THEN tilt right edge down! */
static void test_twist_then_tilt(void)
{
    printf("\n--- Twist 90 deg around screen normal, THEN tilt right edge down 15 deg ---\n");
    attitude_t att;
    attitude_reset(&att);
    quat_t q_init = qaxis(1, 0, 0, 0);
    att.rotation = q_init;
    att.zero = quat_conjugate(q_init);
    att.ready = true;
    /* Step 1: twist screen CCW by +90 deg about body Z */
    const int s1 = 100;
    float dt = 0.01f;
    quat_t q_true = q_init;
    vec3_t w1 = {0, 0, 90.0f * RAD / (s1 * dt)};
    for (int i = 0; i < s1; ++i) {
        q_true = qmul(q_true, qaxis(0, 0, 1, 90.0f / s1));
        vec3_t a = quat_rotate(quat_conjugate(q_true), (vec3_t){0, 0, GRAV});
        attitude_update(&att, a, w1, dt);
    }
    /* Step 2: tilt right edge down (+15 deg about body Y) */
    const int s2 = 100;
    vec3_t w2 = {0, 15.0f * RAD / (s2 * dt), 0};
    for (int i = 0; i < s2; ++i) {
        q_true = qmul(q_true, qaxis(0, 1, 0, 15.0f / s2));
        vec3_t a = quat_rotate(quat_conjugate(q_true), (vec3_t){0, 0, GRAV});
        attitude_update(&att, a, w2, dt);
    }
    vec3_t old_t = attitude_tilt(attitude_relative(&att));
    vec3_t opt_a = attitude_relative_cursor_deg(&att);
    vec3_t lvl = attitude_tilt(att.rotation);
    printf("After +90Z twist + 15Y tilt          | OLD(%+6.1f,%+6.1f) | A(%+6.1f,%+6.1f,tw=%+6.1f) | LVL(%+6.1f,%+6.1f)\n",
           old_t.x, -old_t.y, opt_a.x, opt_a.y, opt_a.z, lvl.x, -lvl.y);
    /* Re-read note: quat_rotation_delta expresses delta in REFERENCE frame!
     * So AFTER twisting body by +90Z, body's +Y axis points along reference -X axis! */
    printf("  (Note: after 90Z twist, body +Y aligns with REF -X, so ref-frame delta reports in REF X/Y!)\n");
}

/* World-Z yaw test: hold at 45 deg pitch (like sofa reading), then turn chair 90 deg around gravity! */
static void test_world_yaw_while_pitched(void)
{
    printf("\n--- Reclined 45 deg pitch, then turn chair 90 deg around world vertical (Z) ---\n");
    attitude_t att;
    attitude_reset(&att);
    quat_t q_init = qaxis(1, 0, 0, 45.0f);
    att.rotation = q_init;
    att.zero = quat_conjugate(q_init);
    att.ready = true;
    quat_t q_true = q_init;
    const int steps = 180;
    float dt = 0.01f;
    for (int i = 0; i < steps; ++i) {
        quat_t dq_world = qaxis(0, 0, 1, 90.0f / steps);
        quat_t q_next = qmul(dq_world, q_true);
        vec3_t w_world = {0, 0, 90.0f * RAD / (steps * dt)};
        vec3_t w_body = quat_rotate(quat_conjugate(q_next), w_world);
        q_true = q_next;
        vec3_t a = quat_rotate(quat_conjugate(q_true), (vec3_t){0, 0, GRAV});
        attitude_update(&att, a, w_body, dt);
    }
    vec3_t old_t = attitude_tilt(attitude_relative(&att));
    vec3_t opt_a = attitude_relative_cursor_deg(&att);
    vec3_t lvl = attitude_tilt(att.rotation);
    printf("45X pitch + 90 deg world-Z yaw       | OLD(%+6.1f,%+6.1f) | A(%+6.1f,%+6.1f,tw=%+6.1f) | LVL(%+6.1f,%+6.1f)\n",
           old_t.x, -old_t.y, opt_a.x, opt_a.y, opt_a.z, lvl.x, -lvl.y);
}

/* Verify Swing-Twist in attitude_relative_cursor_deg() after large in-plane twists. */
static void test_current_frame_delta_after_twist(void)
{
    printf("\n--- Swing-Twist cross-axis immunity after 90Z / 180Z in-plane twist ---\n");
    attitude_t att;
    quat_t q_init = qaxis(1, 0, 0, 0);
    float dt = 0.01f;
    vec3_t w1 = {0, 0, 90.0f * RAD};
    vec3_t w2 = {0, 15.0f * RAD, 0};

    attitude_reset(&att);
    att.rotation = q_init; att.zero = quat_conjugate(q_init); att.ready = true;
    quat_t q_true = q_init;
    for (int i = 0; i < 100; ++i) {
        q_true = qmul(q_true, qaxis(0, 0, 1, 0.9f));
        attitude_update(&att, quat_rotate(quat_conjugate(q_true), (vec3_t){0, 0, GRAV}), w1, dt);
    }
    for (int i = 0; i < 100; ++i) {
        q_true = qmul(q_true, qaxis(0, 1, 0, 0.15f));
        attitude_update(&att, quat_rotate(quat_conjugate(q_true), (vec3_t){0, 0, GRAV}), w2, dt);
    }
    vec3_t st = attitude_relative_cursor_deg(&att);
    printf("0X+90Z+15Y:   x=%+6.1f  y=%+6.1f  tw=%+6.1f\n", st.x, st.y, st.z);
    if (st.x < 10.0f || fabsf(st.y) > 0.5f) failures++;

    attitude_reset(&att);
    att.rotation = q_init; att.zero = quat_conjugate(q_init); att.ready = true;
    q_true = q_init;
    vec3_t w180 = {0, 0, 180.0f * RAD};
    for (int i = 0; i < 100; ++i) {
        q_true = qmul(q_true, qaxis(0, 0, 1, 1.8f));
        attitude_update(&att, quat_rotate(quat_conjugate(q_true), (vec3_t){0, 0, GRAV}), w180, dt);
    }
    for (int i = 0; i < 100; ++i) {
        q_true = qmul(q_true, qaxis(0, 1, 0, 0.15f));
        attitude_update(&att, quat_rotate(quat_conjugate(q_true), (vec3_t){0, 0, GRAV}), w2, dt);
    }
    st = attitude_relative_cursor_deg(&att);
    printf("0X+180Z+15Y:  x=%+6.1f  y=%+6.1f  tw=%+6.1f\n", st.x, st.y, st.z);
    if (st.x < 10.0f || fabsf(st.y) > 0.5f) failures++;

    quat_t q45 = qaxis(1, 0, 0, 45.0f);
    attitude_reset(&att);
    att.rotation = q45; att.zero = quat_conjugate(q45); att.ready = true;
    q_true = q45;
    vec3_t wx = {-15.0f * RAD, 0, 0};
    for (int i = 0; i < 100; ++i) {
        q_true = qmul(q_true, qaxis(0, 0, 1, 0.9f));
        attitude_update(&att, quat_rotate(quat_conjugate(q_true), (vec3_t){0, 0, GRAV}), w1, dt);
    }
    for (int i = 0; i < 100; ++i) {
        q_true = qmul(q_true, qaxis(1, 0, 0, -0.15f));
        attitude_update(&att, quat_rotate(quat_conjugate(q_true), (vec3_t){0, 0, GRAV}), wx, dt);
    }
    st = attitude_relative_cursor_deg(&att);
    printf("45X+90Z-15X:  x=%+6.1f  y=%+6.1f  tw=%+6.1f\n", st.x, st.y, st.z);
    if (st.y > -10.0f || fabsf(st.x) > 0.5f) failures++;
}

/* Simulate exact epass_imu_cursor integration check for Option A vs LEVEL on flat pose. */
static void test_cursor_direction(void)
{
    printf("\n--- End-to-end cursor pixel direction (start=(180,320)) ---\n");
    epass_imu_cursor_config_t cfg;
    epass_imu_cursor_default_config(&cfg, 360, 640);
    const struct { const char *label; float bx, by, deg; int dx_sign, dy_sign; } cases[] = {
        {"Flat: tilt RIGHT edge down (+12Y)", 0, 1, +12.0f, +1,  0},
        {"Flat: tilt LEFT edge down  (-12Y)", 0, 1, -12.0f, -1,  0},
        {"Flat: tilt TOP edge down   (-12X)", 1, 0, -12.0f,  0, -1},
        {"Flat: tilt BOTTOM edge down(+12X)", 1, 0, +12.0f,  0, +1},
    };
    for (size_t i = 0; i < sizeof(cases)/sizeof(cases[0]); ++i) {
        attitude_t att;
        run_body_motion(&att, qaxis(1, 0, 0, 0), cases[i].bx, cases[i].by, 0, cases[i].deg);
        vec3_t ct = attitude_relative_cursor_deg(&att);
        epass_imu_cursor_t c;
        epass_imu_cursor_init(&c, &cfg);
        epass_imu_cursor_set_enabled(&c, true);
        c.visible = true;
        c.state = IMU_CURSOR_ACTIVE;
        for (uint32_t t = 0; t <= 400; t += 16)
            epass_imu_cursor_update(&c, ct.x, ct.y, 20.0f, 0.016f, t);
        int dx = c.x - 180, dy = c.y - 320;
        printf("%-36s -> cursor=(%3d,%3d) delta=(%+4d,%+4d)\n", cases[i].label, c.x, c.y, dx, dy);
        if (cases[i].dx_sign && dx * cases[i].dx_sign <= 20) failures++;
        if (cases[i].dy_sign && dy * cases[i].dy_sign <= 20) failures++;
    }
}

int main(void)
{
    printf("=== Option A quaternion-delta math simulation ===\n");
    printf("%-36s | %-18s | %-25s | %s\n", "Scenario", "OLD(tilt rel)", "OptA(Log delta)", "LEVEL(grav)");

    quat_t flat = qaxis(1, 0, 0, 0);
    quat_t pitch45 = qaxis(1, 0, 0, 45.0f);
    quat_t vert90 = qaxis(1, 0, 0, 90.0f);
    quat_t upside = qaxis(1, 0, 0, 180.0f);
    quat_t yaw90_pitch45 = qmul(qaxis(0, 0, 1, 90.0f), qaxis(1, 0, 0, 45.0f));

    check_case("Flat: right edge down (+15Y)",      flat,          0, 1, 0, +15, +1,  0, false);
    check_case("Flat: top edge down (-15X)",        flat,          1, 0, 0, -15,  0, -1, false);
    check_case("Flat: in-plane twist (+90Z)",       flat,          0, 0, 1, +90,  0,  0, true);
    check_case("Reclined 45: right down (+15Y)",    pitch45,       0, 1, 0, +15, +1,  0, false);
    check_case("Reclined 45: top down (-15X)",      pitch45,       1, 0, 0, -15,  0, -1, false);
    check_case("Reclined 45: twist (+60Z)",         pitch45,       0, 0, 1, +60,  0,  0, true);
    check_case("Vertical 90: right down (+15Y)",    vert90,        0, 1, 0, +15, +1,  0, false);
    check_case("Vertical 90: top down (-15X)",      vert90,        1, 0, 0, -15,  0, -1, false);
    check_case("Upside-down 180: right down(+15Y)", upside,        0, 1, 0, +15, +1,  0, false);
    check_case("Yaw90+Pitch45: right down (+15Y)",  yaw90_pitch45, 0, 1, 0, +15, +1,  0, false);
    check_case("Yaw90+Pitch45: top down (-15X)",    yaw90_pitch45, 1, 0, 0, -15,  0, -1, false);

    test_twist_then_tilt();
    test_current_frame_delta_after_twist();
    test_world_yaw_while_pitched();
    test_cursor_direction();

    if (failures) {
        fprintf(stderr, "\ntest_cursor_axes: %d failure(s)\n", failures);
        return EXIT_FAILURE;
    }
    printf("\ntest_cursor_axes: PASS\n");
    return EXIT_SUCCESS;
}
