#include "ui.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "epass_theme.h"
#include "tilt.h"
#include "ui_font.h"
#include "ui_gfx.h"

/* epass_theme.h stores RGB tokens; epass_game drawing helpers take ARGB. */
static inline uint32_t col(uint32_t rgb)
{
    return 0xff000000u | rgb;
}

static void footer_two_lines(game_framebuffer_t *fb, const char *line1,
                             const char *line2)
{
    ui_gfx_fill(fb, 0, 584, UI_WIDTH, UI_HEIGHT - 584,
                col(EPASS_COL_HEADER));
    ui_text_center(fb, UI_WIDTH / 2, 592, line1, 2, col(EPASS_COL_SUBTEXT));
    ui_text_center(fb, UI_WIDTH / 2, 615, line2, 2, col(EPASS_COL_SUBTEXT));
}

void ui_draw_systems(game_framebuffer_t *fb, unsigned selected, unsigned volume)
{
    game_draw_fill(fb, col(EPASS_COL_BG_HOME));
    ui_gfx_fill(fb, 0, 0, UI_WIDTH, 78, col(EPASS_COL_HEADER));
    ui_text_center(fb, UI_WIDTH / 2, 17, "RETRO EMULATOR", 3,
                   col(EPASS_COL_TEXT));
    ui_text_center(fb, UI_WIDTH / 2, 50, "VIRTUAL GAME PAD", 1,
                   col(EPASS_COL_MUTED));

    for (unsigned i = 0; i < EMU_SYSTEM_COUNT; ++i) {
        const emu_system_t *sys = emu_system_get(i);
        if (!sys)
            continue;
        bool active = i == selected;
        int y = 96 + (int)i * 92;
        ui_gfx_round_rect(fb, 12, y, 336, 82, 12,
                          col(active ? EPASS_COL_TILE_FOCUS : EPASS_COL_CARD),
                          col(active ? EPASS_COL_ACCENT : EPASS_COL_CARD_BORDER),
                          active ? 2 : 1);
        game_draw_text(fb, 24, y + 12, sys->name, 3,
                       col(EPASS_COL_TEXT));
        game_draw_text(fb, 24, y + 48, sys->subtitle, 2,
                       col(active ? EPASS_COL_ACCENT : EPASS_COL_SUBTEXT));
    }

    {
        bool active = selected == EMU_SYSTEM_COUNT;
        int y = 96 + (int)EMU_SYSTEM_COUNT * 92;
        char vol[32];
        snprintf(vol, sizeof(vol), "VOLUME: %u%%", volume);
        ui_gfx_round_rect(fb, 12, y, 336, 70, 12,
                          col(active ? EPASS_COL_TILE_FOCUS : EPASS_COL_CARD),
                          col(active ? EPASS_COL_ACCENT : EPASS_COL_CARD_BORDER),
                          active ? 2 : 1);
        game_draw_text(fb, 24, y + 12, "SETTINGS", 2, col(EPASS_COL_TEXT));
        game_draw_text(fb, 24, y + 40, vol, 2,
                       col(active ? EPASS_COL_ACCENT : EPASS_COL_SUBTEXT));
    }

    ui_text_center(fb, UI_WIDTH / 2, 466, "1 / 2 : CHOOSE ITEM", 2,
                   col(EPASS_COL_MUTED));
    ui_text_center(fb, UI_WIDTH / 2, 500,
                   "ON-SCREEN PAD USES PHYSICAL 3 TO PRESS", 1,
                   col(EPASS_COL_MUTED));
    footer_two_lines(fb, "1 PREV  2 NEXT", "3 OPEN  4 EXIT");
}

void ui_draw_roms(game_framebuffer_t *fb, const emu_system_t *system,
                  const epass_files_t *files, bool opened, int error,
                  size_t selected, size_t scroll)
{
    (void)error;
    game_draw_fill(fb, col(EPASS_COL_BG_LIST));
    ui_gfx_fill(fb, 0, 0, UI_WIDTH, 44, col(EPASS_COL_HEADER));
    game_draw_text(fb, 12, 15, system ? system->name : "ROM LIST", 2,
                   col(EPASS_COL_TEXT));

    size_t count = files ? files->count : 0;
    if (opened && count) {
        char counter[24];
        snprintf(counter, sizeof(counter), "%u/%u", (unsigned)(selected + 1),
                 (unsigned)count);
        int w = ui_text_width(counter, 2);
        game_draw_text(fb, UI_WIDTH - 12 - w, 15, counter, 2,
                       col(EPASS_COL_ACCENT));
    }

    if (!opened) {
        ui_text_center(fb, UI_WIDTH / 2, 214, "CANNOT READ ROM FOLDER", 2,
                       col(EPASS_COL_DANGER_TEXT));
        if (system)
            ui_text_center(fb, UI_WIDTH / 2, 250, system->folder, 2,
                           col(EPASS_COL_MUTED));
        ui_text_center(fb, UI_WIDTH / 2, 292, "CHECK SD CARD AND RETRY", 2,
                       col(EPASS_COL_SUBTEXT));
    } else if (!count) {
        char hint[64];
        char lead[16] = "NO ROMS FOUND";
        ui_text_center(fb, UI_WIDTH / 2, 214, lead, 2, col(EPASS_COL_SUBTEXT));
        snprintf(hint, sizeof(hint), "PUT ROMS IN /sd/rom/%s",
                 system ? system->folder : "");
        ui_text_center(fb, UI_WIDTH / 2, 250, hint, 1, col(EPASS_COL_MUTED));
        ui_text_center(fb, UI_WIDTH / 2, 292, "LEGAL ROM FILES ONLY", 1,
                       col(EPASS_COL_MUTED));
    } else {
        size_t first = scroll;
        if (first >= count)
            first = count - 1;
        for (size_t row = 0; row < UI_ROM_VISIBLE_ROWS; ++row) {
            size_t index = first + row;
            if (index >= count)
                break;
            bool active = index == selected;
            int y = 52 + (int)row * 44;
            ui_gfx_round_rect(fb, 12, y, 336, 40, 9,
                              col(active ? EPASS_COL_TILE_FOCUS : EPASS_COL_ROW),
                              col(active ? EPASS_COL_ACCENT : EPASS_COL_DIVIDER),
                              active ? 2 : 1);
            ui_font_draw_fit(fb, 24, y + 10, files->names[index], 312, 18,
                             col(active ? EPASS_COL_TEXT : EPASS_COL_SUBTEXT));
        }
        if (first > 0)
            game_draw_text(fb, 174, 46, "^", 1, col(EPASS_COL_ACCENT));
        if (first + UI_ROM_VISIBLE_ROWS < count)
            game_draw_text(fb, 174, 574, "v", 1, col(EPASS_COL_ACCENT));
    }

    footer_two_lines(fb, "1 PREV  2 NEXT", "3 LOAD  4 BACK");
}

static void dpad_button(game_framebuffer_t *fb, const emu_pad_t *pad,
                        emu_button_t button, int x, int y, int size,
                        const char *arrow)
{
    if (!(pad->present_mask & EMU_BUTTON_BIT(button)))
        return;
    bool tilt_mode = pad->tilt_dpad;
    bool focused = !tilt_mode && pad->focus == button;
    bool pressed = tilt_mode
                       ? ((pad->tilt_buttons & EMU_BUTTON_BIT(button)) != 0)
                       : (focused && pad->pressing);
    uint32_t fill, border, fg;
    int bw;
    if (pressed) {
        fill = col(EPASS_COL_ACCENT);
        border = col(EPASS_COL_TEXT);
        fg = col(EPASS_COL_HEADER);
        bw = 3;
    } else if (tilt_mode) {
        /* Muted disabled look: manual focus cannot reach D-pad in tilt mode. */
        fill = col(0x1b1e23);
        border = col(0x2d323a);
        fg = col(0x565e6a);
        bw = 1;
    } else if (focused) {
        fill = col(EPASS_COL_BTN_FOCUS);
        border = col(EPASS_COL_ACCENT);
        fg = col(EPASS_COL_TEXT);
        bw = 3;
    } else {
        fill = col(EPASS_COL_BTN);
        border = col(EPASS_COL_CARD_BORDER);
        fg = col(EPASS_COL_SUBTEXT);
        bw = 1;
    }
    ui_gfx_round_rect(fb, x, y, size, size, size / 5, fill, border, bw);
    int tx = x + (size - ui_text_width(arrow, 3)) / 2;
    int ty = y + (size - 21) / 2;
    game_draw_text(fb, tx, ty, arrow, 3, fg);
}

static void draw_dpad_center(game_framebuffer_t *fb, const emu_pad_t *pad,
                             int x, int y, int size, int r_box, int dot_r)
{
    int cx = x + size / 2;
    int cy = y + size / 2;
    if (!pad->tilt_dpad) {
        ui_gfx_round_rect(fb, x, y, size, size, r_box, col(0x242a31),
                          col(0x2b323a), 1);
        ui_gfx_circle(fb, cx, cy, dot_r, col(EPASS_COL_CARD_BORDER), 0, 0);
        return;
    }
    bool any = (pad->tilt_buttons & EMU_BUTTONS_DPAD) != 0;
    int ring_r = size / 2 - 1;
    int bub_r = size >= 44 ? 7 : 6;
    int max_off = ring_r - bub_r - 2;
    if (max_off < 4)
        max_off = 4;

    /* Clear the center square behind the spirit-level well. */
    ui_gfx_fill(fb, x, y, size, size, col(EPASS_COL_BG_LIST));
    ui_gfx_circle(fb, cx, cy, ring_r, col(0x141920),
                  col(any ? EPASS_COL_ACCENT : EPASS_COL_CARD_BORDER),
                  any ? 2 : 1);
    /* Subtle center reference dot. */
    ui_gfx_circle(fb, cx, cy, 2, col(0x3a424e), 0, 0);

    float nx = pad->tilt_x;
    float ny = pad->tilt_y;
    float mag = hypotf(nx, ny);
    if (mag > 1.0f) {
        nx /= mag;
        ny /= mag;
    }
    int bx = cx + (int)(nx * (float)max_off + (nx >= 0.0f ? 0.5f : -0.5f));
    int by = cy + (int)(ny * (float)max_off + (ny >= 0.0f ? 0.5f : -0.5f));
    ui_gfx_circle(fb, bx, by, bub_r,
                  col(any ? EPASS_COL_ACCENT : EPASS_COL_BLUE),
                  col(any ? EPASS_COL_TEXT : EPASS_COL_ACCENT), 1);
}

static void format_tilt_tag(uint16_t dpad, char *out, size_t out_size)
{
    if (!out || !out_size)
        return;
    size_t pos = 0;
    if (dpad & EMU_BUTTON_BIT(EMU_BUTTON_UP))
        out[pos++] = 'U';
    if (dpad & EMU_BUTTON_BIT(EMU_BUTTON_DOWN))
        out[pos++] = 'D';
    if (dpad & EMU_BUTTON_BIT(EMU_BUTTON_LEFT))
        out[pos++] = 'L';
    if (dpad & EMU_BUTTON_BIT(EMU_BUTTON_RIGHT))
        out[pos++] = 'R';
    if (pos == 0) {
        snprintf(out, out_size, "--");
    } else if (pos < out_size) {
        out[pos] = '\0';
    }
}

void ui_draw_tilt_dpad(game_framebuffer_t *fb, const emu_pad_t *pad)
{
    if (!fb || !pad || !pad->tilt_dpad)
        return;
    bool has_shoulders =
        (pad->present_mask &
         (EMU_BUTTON_BIT(EMU_BUTTON_L) | EMU_BUTTON_BIT(EMU_BUTTON_R))) != 0;
    if (!has_shoulders) {
        dpad_button(fb, pad, EMU_BUTTON_UP, 74, 392, 44, "^");
        dpad_button(fb, pad, EMU_BUTTON_LEFT, 24, 440, 44, "<");
        draw_dpad_center(fb, pad, 74, 440, 44, 8, 5);
        dpad_button(fb, pad, EMU_BUTTON_RIGHT, 124, 440, 44, ">");
        dpad_button(fb, pad, EMU_BUTTON_DOWN, 74, 488, 44, "v");
    } else {
        dpad_button(fb, pad, EMU_BUTTON_UP, 60, 436, 36, "^");
        dpad_button(fb, pad, EMU_BUTTON_LEFT, 20, 476, 36, "<");
        draw_dpad_center(fb, pad, 60, 476, 36, 7, 4);
        dpad_button(fb, pad, EMU_BUTTON_RIGHT, 100, 476, 36, ">");
        dpad_button(fb, pad, EMU_BUTTON_DOWN, 60, 516, 36, "v");
    }
}

static void round_button(game_framebuffer_t *fb, const emu_pad_t *pad,
                         emu_button_t button, int cx, int cy, int radius,
                         const char *label, int scale)
{
    if (!(pad->present_mask & EMU_BUTTON_BIT(button)))
        return;
    bool focused = pad->focus == button;
    bool pressed = focused && pad->pressing;
    uint32_t fill = pressed ? col(EPASS_COL_ACCENT)
                            : (focused ? col(EPASS_COL_BTN_FOCUS)
                                       : col(EPASS_COL_BTN));
    uint32_t border = pressed ? col(EPASS_COL_TEXT)
                              : (focused ? col(EPASS_COL_ACCENT)
                                         : col(EPASS_COL_CARD_BORDER));
    uint32_t fg = pressed ? col(EPASS_COL_HEADER) : col(EPASS_COL_TEXT);
    ui_gfx_circle(fb, cx, cy, radius, fill, border,
                  focused || pressed ? 3 : 2);
    int w = ui_text_width(label, scale);
    int h = 7 * scale;
    game_draw_text(fb, cx - w / 2, cy - h / 2, label, scale, fg);
}

static void pill_button(game_framebuffer_t *fb, const emu_pad_t *pad,
                        emu_button_t button, int cx, int y, int w, int h,
                        const char *label, int scale)
{
    if (!(pad->present_mask & EMU_BUTTON_BIT(button)))
        return;
    bool focused = pad->focus == button;
    bool pressed = focused && pad->pressing;
    uint32_t fill = pressed ? col(EPASS_COL_ACCENT)
                            : (focused ? col(EPASS_COL_BTN_FOCUS)
                                       : col(EPASS_COL_BTN));
    uint32_t border = pressed ? col(EPASS_COL_TEXT)
                              : (focused ? col(EPASS_COL_ACCENT)
                                         : col(EPASS_COL_CARD_BORDER));
    uint32_t fg = pressed ? col(EPASS_COL_HEADER) : col(EPASS_COL_TEXT);
    ui_gfx_round_rect(fb, cx - w / 2, y, w, h, h / 2, fill, border,
                      focused || pressed ? 3 : 1);
    int tw = ui_text_width(label, scale);
    game_draw_text(fb, cx - tw / 2, y + (h - 7 * scale) / 2, label, scale, fg);
}

void ui_draw_play_chrome(game_framebuffer_t *fb, const emu_system_t *system,
                         const emu_pad_t *pad)
{
    game_draw_fill(fb, col(EPASS_COL_BG_LIST));

    ui_gfx_fill(fb, 0, 0, UI_WIDTH, 30, col(EPASS_COL_HEADER));
    game_draw_text(fb, 12, 8, system->name, 2, col(EPASS_COL_TEXT));

    /* Outer border + recessed game box. ui_draw_game_pixels overlays inside it. */
    ui_gfx_fill(fb, UI_GAME_X - 2, UI_GAME_Y - 2, UI_GAME_W + 4,
                UI_GAME_H + 4, col(EPASS_COL_CARD_BORDER));
    ui_gfx_fill(fb, UI_GAME_X, UI_GAME_Y, UI_GAME_W, UI_GAME_H,
                0xff081018u);

    const char *label = emu_button_label(pad->focus);
    char status[48];
    if (pad->tilt_dpad) {
        char tilt_tag[8];
        format_tilt_tag(pad->tilt_buttons, tilt_tag, sizeof(tilt_tag));
        snprintf(status, sizeof(status), "%s:%s  TILT:%s",
                 pad->pressing ? "PRESS" : "FOCUS", label, tilt_tag);
    } else {
        snprintf(status, sizeof(status), "%s: %s",
                 pad->pressing ? "PRESS" : "FOCUS", label);
    }
    ui_text_center(fb, UI_WIDTH / 2, 326, status, 2,
                   col(pad->pressing ? EPASS_COL_WARN : EPASS_COL_ACCENT));
    ui_text_center(fb, UI_WIDTH / 2, 347, "1 PREV  2 NEXT", 2,
                   col(EPASS_COL_SUBTEXT));
    ui_text_center(fb, UI_WIDTH / 2, 365,
                   pad->tilt_dpad ? "TILT DIR  3 PRESS  4 MENU"
                                  : "HOLD 3 PRESS   4 MENU",
                   2, col(EPASS_COL_SUBTEXT));

    bool has_shoulders =
        (pad->present_mask &
         (EMU_BUTTON_BIT(EMU_BUTTON_L) | EMU_BUTTON_BIT(EMU_BUTTON_R))) != 0;
    if (!has_shoulders) {
        /* First-round 8-button layout (GB/GBC, NES). */
        dpad_button(fb, pad, EMU_BUTTON_UP, 74, 392, 44, "^");
        dpad_button(fb, pad, EMU_BUTTON_LEFT, 24, 440, 44, "<");
        draw_dpad_center(fb, pad, 74, 440, 44, 8, 5);
        dpad_button(fb, pad, EMU_BUTTON_RIGHT, 124, 440, 44, ">");
        dpad_button(fb, pad, EMU_BUTTON_DOWN, 74, 488, 44, "v");
        round_button(fb, pad, EMU_BUTTON_B, 231, 486, 34, "B", 4);
        round_button(fb, pad, EMU_BUTTON_A, 299, 438, 34, "A", 4);
        pill_button(fb, pad, EMU_BUTTON_SELECT, 110, 570, 116, 42, "SELECT", 2);
        pill_button(fb, pad, EMU_BUTTON_START, 250, 570, 116, 42, "START", 2);
    } else {
        /* GBA superset layout: two shoulder pills plus the same 8 keys,
         * compacted so all ten fit above the footer. */
        pill_button(fb, pad, EMU_BUTTON_L, 68, 388, 88, 36, "L", 3);
        pill_button(fb, pad, EMU_BUTTON_R, 292, 388, 88, 36, "R", 3);

        dpad_button(fb, pad, EMU_BUTTON_UP, 60, 436, 36, "^");
        dpad_button(fb, pad, EMU_BUTTON_LEFT, 20, 476, 36, "<");
        draw_dpad_center(fb, pad, 60, 476, 36, 7, 4);
        dpad_button(fb, pad, EMU_BUTTON_RIGHT, 100, 476, 36, ">");
        dpad_button(fb, pad, EMU_BUTTON_DOWN, 60, 516, 36, "v");

        round_button(fb, pad, EMU_BUTTON_B, 222, 508, 30, "B", 4);
        round_button(fb, pad, EMU_BUTTON_A, 292, 466, 30, "A", 4);

        pill_button(fb, pad, EMU_BUTTON_SELECT, 110, 558, 104, 38, "SELECT", 2);
        pill_button(fb, pad, EMU_BUTTON_START, 250, 558, 104, 38, "START", 2);
    }

    ui_gfx_fill(fb, 0, 622, UI_WIDTH, UI_HEIGHT - 622,
                col(EPASS_COL_HEADER));
    ui_text_center(fb, UI_WIDTH / 2, 627, "PHYSICAL 3 = PRESS FOCUSED KEY", 1,
                   col(EPASS_COL_MUTED));
}

void ui_draw_game_pixels(game_framebuffer_t *fb, const uint16_t *pixels,
                         int width, int height, int stride)
{
    if (!fb || !pixels || width <= 0 || height <= 0 || stride < width ||
        fb->format != GAME_PIXEL_FORMAT_RGB565)
        return;
    int sx = UI_GAME_W / width;
    int sy = UI_GAME_H / height;
    int scale = sx < sy ? sx : sy;
    if (scale < 1)
        return;
    int dw = width * scale;
    int dh = height * scale;
    int ox = UI_GAME_X + (UI_GAME_W - dw) / 2;
    int oy = UI_GAME_Y + (UI_GAME_H - dh) / 2;

    for (int y = 0; y < height; ++y) {
        const uint16_t *src = pixels + (size_t)y * stride;
        for (int py = 0; py < scale; ++py) {
            int dy = oy + y * scale + py;
            if (dy < 0 || dy >= fb->height)
                continue;
            uint16_t *dst =
                (uint16_t *)((uint8_t *)fb->pixels + (size_t)dy * fb->pitch) +
                ox;
            if (scale == 1) {
                memcpy(dst, src, (size_t)width * sizeof(uint16_t));
            } else {
                for (int x = 0; x < width; ++x) {
                    uint16_t c = src[x];
                    for (int px = 0; px < scale; ++px)
                        dst[x * scale + px] = c;
                }
            }
        }
    }
}

void ui_draw_pause_menu(game_framebuffer_t *fb, unsigned selected,
                        const char *status)
{
    static const char *const labels[UI_MENU_COUNT] = {
        "CONTINUE", "SAVE STATE", "LOAD STATE", "RESTART",
        "SETTINGS", "EXIT TO ROM LIST", "EXIT EMULATOR",
    };
    const int px = 32, py = 92, pw = 296, ph = 456;
    ui_gfx_round_rect(fb, px, py, pw, ph, 16, col(EPASS_COL_CARD),
                      col(EPASS_COL_ACCENT), 2);
    ui_text_center(fb, UI_WIDTH / 2, py + 18, "PAUSED", 3,
                   col(EPASS_COL_TEXT));
    for (unsigned i = 0; i < UI_MENU_COUNT; ++i) {
        bool active = i == selected;
        bool danger = (i == UI_MENU_EXIT_APP);
        bool warn = (i == UI_MENU_RESTART);
        int y = py + 62 + (int)i * 48;
        uint32_t fill = active ? (danger ? EPASS_COL_BTN_DANGER
                                         : (warn ? EPASS_COL_WARN
                                                 : EPASS_COL_BTN_FOCUS))
                               : EPASS_COL_BTN;
        uint32_t border = active ? (danger ? EPASS_COL_DANGER_TEXT
                                           : (warn ? EPASS_COL_TEXT
                                                   : EPASS_COL_ACCENT))
                                 : EPASS_COL_CARD_BORDER;
        uint32_t fg = active ? (warn ? EPASS_COL_HEADER : EPASS_COL_TEXT)
                             : (danger ? EPASS_COL_DANGER_TEXT
                                       : (warn ? EPASS_COL_WARN
                                               : EPASS_COL_SUBTEXT));
        ui_gfx_round_rect(fb, 50, y, 260, 40, 10, col(fill), col(border),
                          active ? 2 : 1);
        ui_text_center(fb, UI_WIDTH / 2, y + 13, labels[i], 2, col(fg));
    }
    if (status && *status)
        ui_text_center(fb, UI_WIDTH / 2, py + 402, status, 2,
                       col(EPASS_COL_ACCENT));
    ui_text_center(fb, UI_WIDTH / 2, py + 428, "3 OK   4 BACK", 2,
                   col(EPASS_COL_SUBTEXT));
}

void ui_draw_slots(game_framebuffer_t *fb, bool saving, unsigned selected,
                   const emu_slot_info_t slots[EMU_SAVE_SLOTS],
                   const char *status)
{
    const int px = 32, py = 156, pw = 296, ph = 326;
    ui_gfx_round_rect(fb, px, py, pw, ph, 16, col(EPASS_COL_CARD),
                      col(EPASS_COL_ACCENT), 2);
    ui_text_center(fb, UI_WIDTH / 2, py + 22,
                   saving ? "SAVE STATE" : "LOAD STATE", 3,
                   col(EPASS_COL_TEXT));
    for (unsigned i = 0; i < EMU_SAVE_SLOTS; ++i) {
        bool active = i == selected;
        int y = py + 72 + (int)i * 58;
        ui_gfx_round_rect(fb, 50, y, 260, 48, 10,
                          col(active ? EPASS_COL_BTN_FOCUS : EPASS_COL_BTN),
                          col(active ? EPASS_COL_ACCENT : EPASS_COL_CARD_BORDER),
                          active ? 2 : 1);
        char line[44];
        if (slots && slots[i].exists) {
            if (slots[i].mtime > 0) {
                time_t t = (time_t)slots[i].mtime;
                struct tm tmv;
                if (localtime_r(&t, &tmv))
                    snprintf(line, sizeof(line), "S%u %02d-%02d %02d:%02d",
                             i + 1u, tmv.tm_mon + 1, tmv.tm_mday,
                             tmv.tm_hour, tmv.tm_min);
                else
                    snprintf(line, sizeof(line), "SLOT %u  (%u KB)", i + 1u,
                             (unsigned)((slots[i].state_bytes + 1023u) / 1024u));
            } else {
                snprintf(line, sizeof(line), "SLOT %u  (%u KB)", i + 1u,
                         (unsigned)((slots[i].state_bytes + 1023u) / 1024u));
            }
        } else {
            snprintf(line, sizeof(line), "SLOT %u  EMPTY", i + 1u);
        }
        ui_text_center(fb, UI_WIDTH / 2, y + 17, line, 2,
                       col(active ? EPASS_COL_TEXT : EPASS_COL_SUBTEXT));
    }
    if (status && *status)
        ui_text_center(fb, UI_WIDTH / 2, py + 258, status, 2,
                       col(EPASS_COL_WARN));
    ui_text_center(fb, UI_WIDTH / 2, py + 288,
                   saving ? "3 SAVE   4 CANCEL" : "3 LOAD   4 CANCEL", 2,
                   col(EPASS_COL_SUBTEXT));
}

void ui_draw_settings(game_framebuffer_t *fb, const ui_settings_view_t *view)
{
    if (!view)
        return;
    if (!view->from_pause) {
        game_draw_fill(fb, col(EPASS_COL_BG_LIST));
        ui_gfx_fill(fb, 0, 0, UI_WIDTH, 44, col(EPASS_COL_HEADER));
        ui_text_center(fb, UI_WIDTH / 2, 15, "SETTINGS", 2, col(EPASS_COL_TEXT));
    }
    const int px = 28, py = 76, pw = 304, ph = 408;
    ui_gfx_round_rect(fb, px, py, pw, ph, 16, col(EPASS_COL_CARD),
                      col(EPASS_COL_ACCENT), 2);
    ui_text_center(fb, UI_WIDTH / 2, py + 16,
                   view->from_pause ? "SETTINGS" : "AUDIO & INPUT", 3,
                   col(EPASS_COL_TEXT));

    /* Row 0: VOLUME */
    {
        bool active = view->selected == UI_SET_VOLUME;
        bool editing = active && view->editing;
        int y = py + 52;
        ui_gfx_round_rect(fb, 46, y, 268, 66, 10,
                          col(editing ? EPASS_COL_BTN_FOCUS
                                      : (active ? EPASS_COL_TILE_FOCUS : EPASS_COL_BTN)),
                          col(active ? EPASS_COL_ACCENT : EPASS_COL_CARD_BORDER),
                          active ? 2 : 1);
        char line[32];
        if (editing)
            snprintf(line, sizeof(line), "VOL  < %u%% >", view->volume);
        else
            snprintf(line, sizeof(line), "VOLUME: %u%%", view->volume);
        ui_text_center(fb, UI_WIDTH / 2, y + 12, line, 2,
                       col(active ? EPASS_COL_TEXT : EPASS_COL_SUBTEXT));
        const int bx = 66, by = y + 42, bw = 228, bh = 12;
        ui_gfx_round_rect(fb, bx, by, bw, bh, 6, col(0x1b1e23),
                          col(EPASS_COL_CARD_BORDER), 1);
        int fill_w = (int)((view->volume > 100u ? 100u : view->volume) *
                           (unsigned)(bw - 4) / 100u);
        if (fill_w > 0)
            ui_gfx_round_rect(fb, bx + 2, by + 2, fill_w, bh - 4, 4,
                              col(EPASS_COL_ACCENT), col(EPASS_COL_ACCENT), 0);
    }

    /* Row 1: TILT D-PAD */
    {
        bool active = view->selected == UI_SET_TILT_DPAD;
        int y = py + 128;
        ui_gfx_round_rect(fb, 46, y, 268, 46, 10,
                          col(active ? EPASS_COL_TILE_FOCUS : EPASS_COL_BTN),
                          col(active ? EPASS_COL_ACCENT : EPASS_COL_CARD_BORDER),
                          active ? 2 : 1);
        char line[32];
        snprintf(line, sizeof(line), "TILT D-PAD: %s",
                 view->tilt_dpad ? "ON" : "OFF");
        ui_text_center(fb, UI_WIDTH / 2, y + 16, line, 2,
                       col(view->tilt_dpad
                               ? EPASS_COL_ACCENT
                               : (active ? EPASS_COL_TEXT : EPASS_COL_SUBTEXT)));
    }

    /* Row 2: TILT SENS */
    {
        bool active = view->selected == UI_SET_TILT_SENS;
        int y = py + 184;
        ui_gfx_round_rect(fb, 46, y, 268, 46, 10,
                          col(active ? EPASS_COL_TILE_FOCUS
                                     : (view->tilt_dpad ? EPASS_COL_BTN : 0x1b1e23)),
                          col(active ? EPASS_COL_ACCENT : EPASS_COL_CARD_BORDER),
                          active ? 2 : 1);
        float on_deg = 0.0f;
        emu_tilt_sens_params(view->tilt_sens, &on_deg, NULL, NULL);
        char line[40];
        snprintf(line, sizeof(line), "SENS: %s (%d DEG)",
                 emu_tilt_sens_label(view->tilt_sens), (int)(on_deg + 0.5f));
        ui_text_center(fb, UI_WIDTH / 2, y + 16, line, 2,
                       col(view->tilt_dpad
                               ? (active ? EPASS_COL_TEXT : EPASS_COL_SUBTEXT)
                               : EPASS_COL_MUTED));
    }

    /* Row 3: GBA FRAMESKIP */
    {
        static const char *const fs_lbl[] = { "OFF", "1", "2", "AUTO" };
        bool active = view->selected == UI_SET_FRAMESKIP;
        int y = py + 240;
        ui_gfx_round_rect(fb, 46, y, 268, 46, 10,
                          col(active ? EPASS_COL_TILE_FOCUS : EPASS_COL_BTN),
                          col(active ? EPASS_COL_ACCENT : EPASS_COL_CARD_BORDER),
                          active ? 2 : 1);
        char line[40];
        snprintf(line, sizeof(line), "GBA SKIP: %s",
                 fs_lbl[view->frameskip <= 3u ? view->frameskip : 0u]);
        ui_text_center(fb, UI_WIDTH / 2, y + 16, line, 2,
                       col(active ? EPASS_COL_TEXT : EPASS_COL_SUBTEXT));
    }

    /* Row 4: BACK */
    {
        bool active = view->selected == UI_SET_BACK;
        int y = py + 298;
        ui_gfx_round_rect(fb, 46, y, 268, 44, 10,
                          col(active ? EPASS_COL_BTN_FOCUS : EPASS_COL_BTN),
                          col(active ? EPASS_COL_ACCENT : EPASS_COL_CARD_BORDER),
                          active ? 2 : 1);
        ui_text_center(fb, UI_WIDTH / 2, y + 15, "SAVE & BACK", 2,
                       col(active ? EPASS_COL_TEXT : EPASS_COL_SUBTEXT));
    }

    ui_text_center(fb, UI_WIDTH / 2, py + 356,
                   view->tilt_dpad
                       ? (view->imu_online ? "AUTO-ZERO ON RESUME"
                                           : "NO IMU DETECTED")
                       : "KEY 3: EDIT / TOGGLE",
                   1, col(EPASS_COL_MUTED));
    ui_text_center(fb, UI_WIDTH / 2, py + 376,
                   view->editing ? "1 -5%  2 +5%  3/4 DONE"
                                 : "1/2 MOVE  3 OK  4 BACK",
                   2, col(EPASS_COL_SUBTEXT));
    if (!view->from_pause)
        footer_two_lines(fb,
                         view->editing ? "1 -5%  2 +5%" : "1 PREV  2 NEXT",
                         view->editing ? "3 / 4 DONE" : "3 OK  4 BACK");
}

void ui_draw_audio_status(game_framebuffer_t *fb, const char *status)
{
    char line[48];
    snprintf(line, sizeof(line), "AUDIO: %s", status && *status ? status : "IDLE");
    ui_gfx_round_rect(fb, 48, 504, 264, 34, 8, col(EPASS_COL_CARD),
                      col(EPASS_COL_CARD_BORDER), 1);
    ui_text_center(fb, UI_WIDTH / 2, 514, line, 2, col(EPASS_COL_MUTED));
}

void ui_draw_error(game_framebuffer_t *fb, const char *message)
{
    game_draw_fill(fb, col(EPASS_COL_BG_LIST));
    ui_gfx_fill(fb, 0, 0, UI_WIDTH, 44, col(EPASS_COL_HEADER));
    ui_text_center(fb, UI_WIDTH / 2, 15, "LOAD FAILED", 2,
                   col(EPASS_COL_DANGER_TEXT));
    ui_gfx_round_rect(fb, 24, 120, 312, 360, 14, col(EPASS_COL_CARD),
                      col(EPASS_COL_BTN_DANGER), 2);
    ui_text_center(fb, UI_WIDTH / 2, 148, "ERROR", 3,
                   col(EPASS_COL_DANGER_TEXT));

    char clean[400];
    ui_text_fit(clean, sizeof(clean), message ? message : "Rom load failed",
                300);
    /* Character wrap is deliberate: core messages may be long or unspaced. */
    const size_t cols = 25;
    size_t len = strlen(clean);
    int line = 0;
    for (size_t off = 0; off < len && line < 10; ++off) {
        size_t span = len - off;
        if (span > cols)
            span = cols;
        if (off + span < len) {
            size_t br = span;
            while (br > 0 && clean[off + br] != ' ')
                --br;
            if (br > 0 && clean[off + br] == ' ')
                span = br;
        }
        char row[32];
        if (span >= sizeof(row))
            span = sizeof(row) - 1;
        memcpy(row, clean + off, span);
        row[span] = '\0';
        game_draw_text(fb, 42, 210 + line * 25, row, 2,
                       col(EPASS_COL_TEXT));
        off += span;
        if (off < len && clean[off] == ' ')
            ++off;
        --off; /* loop increment advances into the next chunk */
        ++line;
    }

    ui_gfx_fill(fb, 0, 584, UI_WIDTH, UI_HEIGHT - 584,
                col(EPASS_COL_HEADER));
    ui_text_center(fb, UI_WIDTH / 2, 596, "3 / 4 : BACK TO ROM LIST", 2,
                   col(EPASS_COL_SUBTEXT));
    ui_text_center(fb, UI_WIDTH / 2, 618, "SAVES STORED IN /SD/CONFIG/EMULATOR", 1,
                   col(EPASS_COL_MUTED));
}
