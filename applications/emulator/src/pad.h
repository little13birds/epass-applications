#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "systems.h"

/*
 * Pure virtual-gamepad state. It has no platform, UI, or core dependencies.
 *
 * Physical intent enters as:
 *   prev/next     : focus move (button press or front-end repeat)
 *   confirm_down  : current physical KEY_3 level
 *   back_pressed  : physical KEY_4 rising edge
 * and leaves as:
 *   buttons_out   : bitset of emu_button_t currently pressed in the core
 *   back_requested: caller should open the pause menu and release core input
 *
 * At most one virtual button is pressed at once. Holding confirm keeps that
 * button at level 1; it never re-triggers focus or menu navigation.
 */
typedef struct {
    uint16_t present_mask;  /* enabled emu_button_t bits */
    emu_button_t focus;     /* highlighted virtual button */
    bool pressing;          /* focus is currently held through confirm */
    bool confirm_down;      /* last raw confirm level seen by this pad */
    bool tilt_dpad;         /* when true, D-pad excluded from KEY_1/2 focus */
    uint16_t tilt_buttons;  /* D-pad bits currently driven by IMU tilt */
    float tilt_x;           /* normalized bubble offset [-1, +1], +right */
    float tilt_y;           /* normalized bubble offset [-1, +1], +down */
    uint16_t buttons;       /* last output bitset (focus | tilt) */
} emu_pad_t;

/* Initial focus is A when available, otherwise the first enabled button. */
bool emu_pad_init(emu_pad_t *pad, uint16_t present_mask);

/* Enable/disable IMU tilt mode for the D-pad. When enabled, focus skips the
 * four direction buttons and moves away from them immediately. */
void emu_pad_set_tilt_mode(emu_pad_t *pad, bool enabled);

/* Update the IMU-driven D-pad state and normalized spirit-level bubble offset.
 * Only takes effect while tilt_dpad is enabled. */
void emu_pad_set_tilt(emu_pad_t *pad, float nx, float ny, uint16_t dpad_bits);

/* Call every input poll (also while a menu is open if confirm is down). */
void emu_pad_update(emu_pad_t *pad, bool prev, bool next, bool confirm_down,
                    bool back_pressed, uint16_t *buttons_out,
                    bool *back_requested);

/* Drop the held virtual button without forgetting the raw confirm level.
 * If physical KEY_3 is still down, it must be released before it can press
 * another virtual button. */
void emu_pad_release(emu_pad_t *pad);

/* Re-baseline confirm level after changing app state. Never presses a key. */
void emu_pad_sync(emu_pad_t *pad, bool confirm_down);
