#include "tilt.h"

#include <math.h>
#include <stdlib.h>

#include "systems.h"

#ifdef EMU_HAVE_IMU
#include "attitude.h"
#include "imu_cal.h"
#include "sensor.h"
#endif

typedef struct {
    float on_deg;
    float off_deg;
    float full_deg;
    const char *label;
} tilt_profile_t;

static const tilt_profile_t k_profiles[EMU_TILT_SENS_COUNT] = {
    {18.0f, 13.0f, 26.0f, "LOW"},
    {14.0f, 10.0f, 22.0f, "MED-LO"},
    {11.0f,  7.5f, 18.0f, "STD"},
    { 8.0f,  5.0f, 14.0f, "HIGH"},
    { 6.0f,  3.5f, 11.0f, "MAX"},
};

static uint8_t clamp_sens(uint8_t sens)
{
    return sens < EMU_TILT_SENS_COUNT ? sens : EMU_TILT_SENS_DEFAULT;
}

const char *emu_tilt_sens_label(uint8_t sens)
{
    return k_profiles[clamp_sens(sens)].label;
}

void emu_tilt_sens_params(uint8_t sens, float *on_deg, float *off_deg,
                          float *full_deg)
{
    const tilt_profile_t *p = &k_profiles[clamp_sens(sens)];
    if (on_deg)
        *on_deg = p->on_deg;
    if (off_deg)
        *off_deg = p->off_deg;
    if (full_deg)
        *full_deg = p->full_deg;
}

static bool axis_active(float v, bool was_on, float on_deg, float off_deg)
{
    return was_on ? (v >= off_deg) : (v >= on_deg);
}

uint16_t emu_tilt_eval(float tilt_x_deg, float tilt_y_deg, uint8_t sens,
                       uint16_t prev_dpad, float *nx_out, float *ny_out)
{
    const tilt_profile_t *p = &k_profiles[clamp_sens(sens)];
    if (!isfinite(tilt_x_deg))
        tilt_x_deg = 0.0f;
    if (!isfinite(tilt_y_deg))
        tilt_y_deg = 0.0f;

    float nx = tilt_x_deg / p->full_deg;
    float ny = tilt_y_deg / p->full_deg;
    float mag = hypotf(nx, ny);
    if (mag > 1.0f) {
        nx /= mag;
        ny /= mag;
    }
    if (nx_out)
        *nx_out = nx;
    if (ny_out)
        *ny_out = ny;

    uint16_t out = 0;
    if (axis_active(-tilt_y_deg, (prev_dpad & EMU_BUTTON_BIT(EMU_BUTTON_UP)) != 0,
                    p->on_deg, p->off_deg))
        out |= EMU_BUTTON_BIT(EMU_BUTTON_UP);
    if (axis_active(tilt_y_deg, (prev_dpad & EMU_BUTTON_BIT(EMU_BUTTON_DOWN)) != 0,
                    p->on_deg, p->off_deg))
        out |= EMU_BUTTON_BIT(EMU_BUTTON_DOWN);
    if (axis_active(-tilt_x_deg, (prev_dpad & EMU_BUTTON_BIT(EMU_BUTTON_LEFT)) != 0,
                    p->on_deg, p->off_deg))
        out |= EMU_BUTTON_BIT(EMU_BUTTON_LEFT);
    if (axis_active(tilt_x_deg, (prev_dpad & EMU_BUTTON_BIT(EMU_BUTTON_RIGHT)) != 0,
                    p->on_deg, p->off_deg))
        out |= EMU_BUTTON_BIT(EMU_BUTTON_RIGHT);
    return out;
}

#ifdef EMU_HAVE_IMU
typedef struct {
    imu_sensor_t sensor;
    attitude_t att;
    epass_imu_cal_t cal;
} emu_tilt_hw_t;

bool emu_tilt_open(emu_tilt_t *tilt)
{
    if (!tilt)
        return false;
    if (tilt->open)
        return tilt->online;
    emu_tilt_hw_t *hw = calloc(1, sizeof(*hw));
    if (!hw)
        return false;
    tilt->impl = hw;
    tilt->open = true;
    tilt->online = false;
    tilt->cal_dirty = false;
    tilt->last_ms = 0;
    tilt->next_probe_ms = 0;
    (void)epass_imu_cal_load(&hw->cal);
    if (imu_sensor_open(&hw->sensor)) {
        tilt->online = true;
        vec3_t a = {0.0f, 0.0f, 9.80665f}, g = {0};
        (void)imu_sensor_read(&hw->sensor, &a, &g);
        attitude_init_with_bias(&hw->att, hw->cal.gyro_bias, sensor_to_board(a));
        attitude_recenter(&hw->att);
    }
    return tilt->online;
}

void emu_tilt_close(emu_tilt_t *tilt)
{
    if (!tilt || !tilt->open)
        return;
    emu_tilt_hw_t *hw = (emu_tilt_hw_t *)tilt->impl;
    if (hw) {
        if (tilt->cal_dirty && hw->cal.valid && !hw->sensor.demo)
            (void)epass_imu_cal_save(&hw->cal);
        if (tilt->online)
            imu_sensor_close(&hw->sensor);
        free(hw);
    }
    tilt->impl = NULL;
    tilt->open = false;
    tilt->online = false;
    tilt->cal_dirty = false;
    tilt->last_ms = 0;
    tilt->next_probe_ms = 0;
}

void emu_tilt_recenter(emu_tilt_t *tilt)
{
    if (!tilt || !tilt->open || !tilt->impl)
        return;
    emu_tilt_hw_t *hw = (emu_tilt_hw_t *)tilt->impl;
    (void)epass_imu_cal_load(&hw->cal);
    if (tilt->online && hw->att.ready)
        attitude_recenter(&hw->att);
    tilt->last_ms = 0;
}

bool emu_tilt_poll(emu_tilt_t *tilt, uint32_t now_ms, uint8_t sens,
                   uint16_t prev_dpad, uint16_t *dpad_out,
                   float *nx_out, float *ny_out)
{
    if (dpad_out)
        *dpad_out = 0;
    if (nx_out)
        *nx_out = 0.0f;
    if (ny_out)
        *ny_out = 0.0f;
    if (!tilt)
        return false;
    if (!tilt->open)
        (void)emu_tilt_open(tilt);
    emu_tilt_hw_t *hw = (emu_tilt_hw_t *)tilt->impl;
    if (!hw)
        return false;

    if (!tilt->online) {
        if ((int32_t)(now_ms - tilt->next_probe_ms) < 0)
            return false;
        tilt->next_probe_ms = now_ms + 1500u;
        (void)epass_imu_cal_load(&hw->cal);
        if (!imu_sensor_open(&hw->sensor))
            return false;
        tilt->online = true;
        vec3_t a = {0.0f, 0.0f, 9.80665f}, g = {0};
        (void)imu_sensor_read(&hw->sensor, &a, &g);
        attitude_init_with_bias(&hw->att, hw->cal.gyro_bias, sensor_to_board(a));
        attitude_recenter(&hw->att);
        tilt->last_ms = 0;
        return false;
    }

    vec3_t raw_a = {0}, raw_g = {0};
    if (!imu_sensor_read(&hw->sensor, &raw_a, &raw_g)) {
        imu_sensor_close(&hw->sensor);
        tilt->online = false;
        tilt->next_probe_ms = now_ms + 1500u;
        tilt->last_ms = 0;
        return false;
    }
    float dt = tilt->last_ms ? (float)(now_ms - tilt->last_ms) * 0.001f : 0.016f;
    if (dt > 0.12f)
        dt = 0.02f;
    tilt->last_ms = now_ms;

    vec3_t ba = sensor_to_board(raw_a);
    vec3_t bg = sensor_to_board(raw_g);
    attitude_update(&hw->att, ba, bg, dt);
    if (!hw->att.ready)
        return false;
    if (!hw->sensor.demo && attitude_track_bias(&hw->att, ba, bg, dt)) {
        hw->cal.gyro_bias = hw->att.bias;
        hw->cal.valid = true;
        tilt->cal_dirty = true;
    }

    vec3_t ctilt = attitude_relative_cursor_deg(&hw->att);
    epass_imu_cursor_apply_direction(&ctilt, hw->cal.cursor_invert);
    uint16_t dpad = emu_tilt_eval(ctilt.x, ctilt.y, sens, prev_dpad,
                                  nx_out, ny_out);
    if (dpad_out)
        *dpad_out = dpad;
    return true;
}

#else

bool emu_tilt_open(emu_tilt_t *tilt)
{
    if (!tilt)
        return false;
    tilt->open = true;
    tilt->online = false;
    return false;
}

void emu_tilt_close(emu_tilt_t *tilt)
{
    if (!tilt)
        return;
    tilt->open = false;
    tilt->online = false;
    tilt->last_ms = 0;
}

void emu_tilt_recenter(emu_tilt_t *tilt)
{
    if (tilt)
        tilt->last_ms = 0;
}

bool emu_tilt_poll(emu_tilt_t *tilt, uint32_t now_ms, uint8_t sens,
                   uint16_t prev_dpad, uint16_t *dpad_out,
                   float *nx_out, float *ny_out)
{
    (void)tilt;
    (void)now_ms;
    (void)sens;
    (void)prev_dpad;
    if (dpad_out)
        *dpad_out = 0;
    if (nx_out)
        *nx_out = 0.0f;
    if (ny_out)
        *ny_out = 0.0f;
    return false;
}

#endif
