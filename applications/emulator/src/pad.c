#include "pad.h"

#include <stddef.h>

static emu_button_t first_enabled(uint16_t mask)
{
    for (unsigned i = 0; i < EMU_BUTTON_COUNT; ++i) {
        if (mask & EMU_BUTTON_BIT(i))
            return (emu_button_t)i;
    }
    return EMU_BUTTON_UP; /* unreachable for a valid mask */
}

static uint16_t focus_mask(const emu_pad_t *pad)
{
    if (!pad->tilt_dpad)
        return pad->present_mask;
    uint16_t non_dpad = (uint16_t)(pad->present_mask & (uint16_t)~EMU_BUTTONS_DPAD);
    return non_dpad ? non_dpad : pad->present_mask;
}

static float clamp_unit(float v)
{
    return v < -1.0f ? -1.0f : (v > 1.0f ? 1.0f : v);
}

static void refresh_buttons(emu_pad_t *pad)
{
    uint16_t focus_bit = pad->pressing ? EMU_BUTTON_BIT(pad->focus) : 0u;
    pad->buttons = (uint16_t)(focus_bit | pad->tilt_buttons);
}

static emu_button_t step_focus(uint16_t mask, emu_button_t focus, int direction)
{
    unsigned i = (unsigned)focus;
    for (unsigned n = 0; n < EMU_BUTTON_COUNT; ++n) {
        i = (i + EMU_BUTTON_COUNT + direction) % EMU_BUTTON_COUNT;
        if (mask & EMU_BUTTON_BIT(i))
            return (emu_button_t)i;
    }
    return focus;
}

bool emu_pad_init(emu_pad_t *pad, uint16_t present_mask)
{
    if (!pad)
        return false;
    *pad = (emu_pad_t){0};
    if (!present_mask || (present_mask & (uint16_t)~EMU_BUTTONS_VALID))
        return false;
    pad->present_mask = present_mask;
    pad->focus = (present_mask & EMU_BUTTON_BIT(EMU_BUTTON_A))
                     ? EMU_BUTTON_A
                     : first_enabled(present_mask);
    return true;
}

void emu_pad_set_tilt_mode(emu_pad_t *pad, bool enabled)
{
    if (!pad)
        return;
    pad->tilt_dpad = enabled;
    if (!enabled) {
        pad->tilt_buttons = 0;
        pad->tilt_x = 0.0f;
        pad->tilt_y = 0.0f;
        refresh_buttons(pad);
        return;
    }
    uint16_t fmask = focus_mask(pad);
    if (!(fmask & EMU_BUTTON_BIT(pad->focus))) {
        pad->pressing = false;
        pad->focus = (fmask & EMU_BUTTON_BIT(EMU_BUTTON_A))
                         ? EMU_BUTTON_A
                         : first_enabled(fmask);
    }
    refresh_buttons(pad);
}

void emu_pad_set_tilt(emu_pad_t *pad, float nx, float ny, uint16_t dpad_bits)
{
    if (!pad)
        return;
    if (!pad->tilt_dpad) {
        pad->tilt_buttons = 0;
        pad->tilt_x = 0.0f;
        pad->tilt_y = 0.0f;
    } else {
        pad->tilt_x = clamp_unit(nx);
        pad->tilt_y = clamp_unit(ny);
        pad->tilt_buttons = (uint16_t)(dpad_bits & EMU_BUTTONS_DPAD & pad->present_mask);
    }
    refresh_buttons(pad);
}

void emu_pad_release(emu_pad_t *pad)
{
    if (!pad)
        return;
    pad->pressing = false;
    pad->tilt_buttons = 0;
    pad->buttons = 0;
}

void emu_pad_sync(emu_pad_t *pad, bool confirm_down)
{
    if (!pad)
        return;
    pad->pressing = false;
    pad->tilt_buttons = 0;
    pad->buttons = 0;
    pad->confirm_down = confirm_down;
}

void emu_pad_update(emu_pad_t *pad, bool prev, bool next, bool confirm_down,
                    bool back_pressed, uint16_t *buttons_out,
                    bool *back_requested)
{
    if (buttons_out)
        *buttons_out = 0;
    if (back_requested)
        *back_requested = false;
    if (!pad || !pad->present_mask)
        return;

    const bool was_down = pad->confirm_down;
    pad->confirm_down = confirm_down;

    if (back_pressed) {
        /* KEY_4 is front-end input only; never forward it to the core. */
        emu_pad_release(pad);
        if (back_requested)
            *back_requested = true;
    } else if (confirm_down) {
        if (!was_down)
            pad->pressing = true;
        refresh_buttons(pad);
    } else {
        pad->pressing = false;
        uint16_t fmask = focus_mask(pad);
        if (!(fmask & EMU_BUTTON_BIT(pad->focus)))
            pad->focus = (fmask & EMU_BUTTON_BIT(EMU_BUTTON_A))
                             ? EMU_BUTTON_A
                             : first_enabled(fmask);
        if (prev)
            pad->focus = step_focus(fmask, pad->focus, -1);
        if (next)
            pad->focus = step_focus(fmask, pad->focus, +1);
        refresh_buttons(pad);
    }

    if (buttons_out)
        *buttons_out = pad->buttons;
}
