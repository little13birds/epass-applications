#pragma once

#include <stdbool.h>
#include <stdint.h>

enum {
    EMU_TILT_SENS_COUNT = 5u,
    EMU_TILT_SENS_DEFAULT = 2u,
};

typedef struct {
    bool open;
    bool online;
    bool cal_dirty;
    uint32_t last_ms;
    uint32_t next_probe_ms;
    void *impl;
} emu_tilt_t;

const char *emu_tilt_sens_label(uint8_t sens);
void emu_tilt_sens_params(uint8_t sens, float *on_deg, float *off_deg,
                          float *full_deg);

/* Pure Schmitt-trigger tilt -> D-pad evaluator.
 * tilt_x_deg > 0 means right; tilt_y_deg > 0 means down.
 * Returns EMU_BUTTON_BIT(UP|RIGHT|DOWN|LEFT) mask and outputs a circularly
 * clamped bubble offset (nx, ny) in [-1, 1]. */
uint16_t emu_tilt_eval(float tilt_x_deg, float tilt_y_deg, uint8_t sens,
                       uint16_t prev_dpad, float *nx_out, float *ny_out);

/* Hardware IMU lifecycle (no-op stubs when built without EMU_HAVE_IMU). */
bool emu_tilt_open(emu_tilt_t *tilt);
void emu_tilt_close(emu_tilt_t *tilt);
void emu_tilt_recenter(emu_tilt_t *tilt);
bool emu_tilt_poll(emu_tilt_t *tilt, uint32_t now_ms, uint8_t sens,
                   uint16_t prev_dpad, uint16_t *dpad_out,
                   float *nx_out, float *ny_out);
