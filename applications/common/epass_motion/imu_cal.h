#pragma once

#include "attitude.h"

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
    EPASS_IMU_CAL_VERSION = 1u,
};

typedef struct {
    vec3_t gyro_bias;
    bool valid;
    bool cursor_enabled;
    uint32_t samples;
} epass_imu_cal_t;

static inline const char *const *epass_imu_cal_paths(size_t *count)
{
    static const char *const paths[] = {
        "/data/passport-imu.cal",
        "/etc/passport-imu.cal",
        "/sd/.passport-imu.cal",
    };
    if (count)
        *count = sizeof(paths) / sizeof(paths[0]);
    return paths;
}

static inline void epass_imu_cal_default(epass_imu_cal_t *cal)
{
    if (!cal)
        return;
    memset(cal, 0, sizeof(*cal));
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
    vec3_t bias = {0};
    bool ok = fscanf(f, "EIMU V%u %u %u %u %f %f %f",
                     &ver, &valid, &cursor, &samples,
                     &bias.x, &bias.y, &bias.z) == 7 &&
              ver == EPASS_IMU_CAL_VERSION &&
              valid <= 1u && cursor <= 1u &&
              epass_imu_bias_sane(bias);
    fclose(f);
    if (!ok)
        return false;
    cal->gyro_bias = bias;
    cal->valid = (valid != 0u);
    cal->cursor_enabled = (cursor != 0u);
    cal->samples = samples;
    return true;
}

static inline bool epass_imu_cal_save_path(const epass_imu_cal_t *cal, const char *path)
{
    if (!cal || !path || !path[0] || !epass_imu_bias_sane(cal->gyro_bias))
        return false;
    char tmp[256];
    int n = snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    const char *target = (n > 0 && (size_t)n < sizeof(tmp)) ? tmp : path;
    FILE *f = fopen(target, "w");
    if (!f)
        return false;
    int wrote = fprintf(f, "EIMU V%u %u %u %u %.6f %.6f %.6f\n",
                        EPASS_IMU_CAL_VERSION,
                        cal->valid ? 1u : 0u,
                        cal->cursor_enabled ? 1u : 0u,
                        (unsigned)cal->samples,
                        cal->gyro_bias.x, cal->gyro_bias.y, cal->gyro_bias.z);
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
        wrote = fprintf(f, "EIMU V%u %u %u %u %.6f %.6f %.6f\n",
                        EPASS_IMU_CAL_VERSION,
                        cal->valid ? 1u : 0u,
                        cal->cursor_enabled ? 1u : 0u,
                        (unsigned)cal->samples,
                        cal->gyro_bias.x, cal->gyro_bias.y, cal->gyro_bias.z);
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
