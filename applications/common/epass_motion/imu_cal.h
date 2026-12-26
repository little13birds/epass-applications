#pragma once

#include "attitude.h"
#include "../epass_paths/epass_paths.h"

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/*
 * Global, device-level IMU calibration and pointer toggle shared by all apps.
 * Gyro bias is a hardware property persisted once; per-app zero pose stays
 * session-local so apps start tracking immediately without recalibrating.
 */
enum {
    EPASS_IMU_CAL_VERSION = 2u,
    EPASS_IMU_CURSOR_SPEED_COUNT = 5u,
    EPASS_IMU_CURSOR_SPEED_DEFAULT = 1u,
};

typedef struct {
    vec3_t gyro_bias;
    bool valid;
    bool cursor_enabled;
    bool cursor_invert;   /* false (default) = 哪边低往哪边 */
    uint8_t cursor_speed; /* 0..4: 慢速 / 标准 / 较快 / 快速 / 极快 */
    uint32_t samples;
} epass_imu_cal_t;

static inline const char *const *epass_imu_cal_paths(size_t *count)
{
    static char sd_cal_path[512];
    if (!epass_config_path("imu", "cal.ini", sd_cal_path, sizeof(sd_cal_path), false))
        snprintf(sd_cal_path, sizeof(sd_cal_path), "%s", EPASS_SD_CONFIG_DIR "/imu/cal.ini");
    static const char *paths[3];
    paths[0] = "/data/passport-imu.cal";
    paths[1] = "/etc/passport-imu.cal";
    paths[2] = sd_cal_path;
    if (count)
        *count = 3;
    return paths;
}

static inline void epass_imu_cal_default(epass_imu_cal_t *cal)
{
    if (!cal)
        return;
    memset(cal, 0, sizeof(*cal));
    cal->cursor_invert = false;
    cal->cursor_speed = EPASS_IMU_CURSOR_SPEED_DEFAULT;
}

static inline const char *epass_imu_cursor_speed_label(uint8_t speed)
{
    static const char *const labels[EPASS_IMU_CURSOR_SPEED_COUNT] = {
        "慢速", "标准", "较快", "快速", "极快"
    };
    return speed < EPASS_IMU_CURSOR_SPEED_COUNT ? labels[speed] : labels[1];
}

static inline float epass_imu_cursor_speed_range_deg(uint8_t speed)
{
    static const float ranges[EPASS_IMU_CURSOR_SPEED_COUNT] = {
        28.0f, 18.0f, 13.0f, 10.0f, 7.5f
    };
    return speed < EPASS_IMU_CURSOR_SPEED_COUNT ? ranges[speed] : ranges[1];
}

static inline void epass_imu_cursor_apply_speed(float *range_deg,
                                                float *min_alpha,
                                                float *max_alpha,
                                                uint8_t speed)
{
    static const float alpha_scales[EPASS_IMU_CURSOR_SPEED_COUNT] = {
        0.75f, 1.00f, 1.25f, 1.45f, 1.65f
    };
    uint8_t idx = speed < EPASS_IMU_CURSOR_SPEED_COUNT ? speed : EPASS_IMU_CURSOR_SPEED_DEFAULT;
    if (range_deg)
        *range_deg = epass_imu_cursor_speed_range_deg(idx);
    if (min_alpha) {
        float v = (*min_alpha) * alpha_scales[idx];
        *min_alpha = v > 0.45f ? 0.45f : v;
    }
    if (max_alpha) {
        float v = (*max_alpha) * alpha_scales[idx];
        *max_alpha = v > 0.85f ? 0.85f : v;
    }
}

/* Default on hardware ("哪边低往哪边") is opposite of raw Swing-Twist sign. */
static inline void epass_imu_cursor_apply_direction(vec3_t *ctilt, bool invert)
{
    if (!ctilt || invert)
        return;
    ctilt->x = -ctilt->x;
    ctilt->y = -ctilt->y;
}

static inline bool epass_imu_bias_sane(vec3_t b)
{
    return isfinite(b.x) && isfinite(b.y) && isfinite(b.z) &&
           fabsf(b.x) <= 1.0f && fabsf(b.y) <= 1.0f && fabsf(b.z) <= 1.0f;
}

static inline bool epass_imu_cal_load_path(epass_imu_cal_t *cal, const char *path)
{
    if (!cal || !path || !path[0])
        return false;
    FILE *f = fopen(path, "r");
    if (!f)
        return false;
    unsigned ver = 0, valid = 0, cursor = 0, samples = 0;
    unsigned invert = 0, speed = EPASS_IMU_CURSOR_SPEED_DEFAULT;
    vec3_t bias = {0};
    int got = fscanf(f, "EIMU V%u %u %u %u %f %f %f %u %u",
                     &ver, &valid, &cursor, &samples,
                     &bias.x, &bias.y, &bias.z, &invert, &speed);
    fclose(f);
    bool ok = ((ver == 1u && got == 7) ||
               (ver == EPASS_IMU_CAL_VERSION && got == 9 &&
                invert <= 1u && speed < EPASS_IMU_CURSOR_SPEED_COUNT)) &&
              valid <= 1u && cursor <= 1u &&
              epass_imu_bias_sane(bias);
    if (!ok)
        return false;
    cal->gyro_bias = bias;
    cal->valid = (valid != 0u);
    cal->cursor_enabled = (cursor != 0u);
    cal->cursor_invert = (ver >= 2u) ? (invert != 0u) : false;
    cal->cursor_speed = (ver >= 2u) ? (uint8_t)speed : EPASS_IMU_CURSOR_SPEED_DEFAULT;
    cal->samples = samples;
    return true;
}

static inline bool epass_imu_cal_save_path(const epass_imu_cal_t *cal, const char *path)
{
    if (!cal || !path || !path[0] || !epass_imu_bias_sane(cal->gyro_bias))
        return false;
    (void)epass_ensure_parent_dir(path);
    char tmp[256];
    int n = snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    const char *target = (n > 0 && (size_t)n < sizeof(tmp)) ? tmp : path;
    FILE *f = fopen(target, "w");
    if (!f)
        return false;
    uint8_t speed = cal->cursor_speed < EPASS_IMU_CURSOR_SPEED_COUNT
                        ? cal->cursor_speed : EPASS_IMU_CURSOR_SPEED_DEFAULT;
    int wrote = fprintf(f, "EIMU V%u %u %u %u %.6f %.6f %.6f %u %u\n",
                        EPASS_IMU_CAL_VERSION,
                        cal->valid ? 1u : 0u,
                        cal->cursor_enabled ? 1u : 0u,
                        (unsigned)cal->samples,
                        cal->gyro_bias.x, cal->gyro_bias.y, cal->gyro_bias.z,
                        cal->cursor_invert ? 1u : 0u,
                        (unsigned)speed);
    int closed = fclose(f);
    if (wrote < 0 || closed != 0) {
        if (target == tmp)
            remove(tmp);
        return false;
    }
    if (target == tmp && rename(tmp, path) != 0) {
        remove(tmp);
        /* Fallback direct write on filesystems without rename-over-existing. */
        f = fopen(path, "w");
        if (!f)
            return false;
        wrote = fprintf(f, "EIMU V%u %u %u %u %.6f %.6f %.6f %u %u\n",
                        EPASS_IMU_CAL_VERSION,
                        cal->valid ? 1u : 0u,
                        cal->cursor_enabled ? 1u : 0u,
                        (unsigned)cal->samples,
                        cal->gyro_bias.x, cal->gyro_bias.y, cal->gyro_bias.z,
                        cal->cursor_invert ? 1u : 0u,
                        (unsigned)speed);
        return fclose(f) == 0 && wrote >= 0;
    }
    return true;
}

static inline bool epass_imu_cal_load(epass_imu_cal_t *cal)
{
    epass_imu_cal_default(cal);
    size_t count = 0;
    const char *const *paths = epass_imu_cal_paths(&count);
    for (size_t i = 0; i < count; ++i) {
        if (epass_imu_cal_load_path(cal, paths[i]))
            return true;
    }
    return false;
}

static inline bool epass_imu_cal_save(const epass_imu_cal_t *cal)
{
    size_t count = 0;
    const char *const *paths = epass_imu_cal_paths(&count);
    for (size_t i = 0; i < count; ++i) {
        if (epass_imu_cal_save_path(cal, paths[i]))
            return true;
    }
    return false;
}
