#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "epass_game.h"
#include "epass_storage.h"
#include "pad.h"
#include "save.h"
#include "systems.h"

#define UI_WIDTH GAME_LOGICAL_WIDTH
#define UI_HEIGHT GAME_LOGICAL_HEIGHT
#define UI_ROM_VISIBLE_ROWS 12

#define UI_GAME_X 20
#define UI_GAME_Y 34
#define UI_GAME_W 320
#define UI_GAME_H 288

typedef enum {
    UI_MENU_CONTINUE = 0,
    UI_MENU_SAVE_STATE,
    UI_MENU_LOAD_STATE,
    UI_MENU_RESTART,
    UI_MENU_SETTINGS,
    UI_MENU_EXIT_ROM_LIST,
    UI_MENU_EXIT_APP,
    UI_MENU_COUNT
} ui_menu_item_t;

typedef enum {
    UI_SET_VOLUME = 0,
    UI_SET_TILT_DPAD,
    UI_SET_TILT_SENS,
    UI_SET_FRAMESKIP,
    UI_SET_BACK,
    UI_SET_COUNT
} ui_settings_item_t;

typedef struct {
    unsigned volume;
    bool tilt_dpad;
    uint8_t tilt_sens;
    uint8_t frameskip;
    unsigned selected;
    bool editing;
    bool from_pause;
    bool imu_online;
} ui_settings_view_t;

void ui_draw_systems(game_framebuffer_t *fb, unsigned selected, unsigned volume);

void ui_draw_roms(game_framebuffer_t *fb, const emu_system_t *system,
                  const epass_files_t *files, bool opened, int error,
                  size_t selected, size_t scroll);

/* Static play-screen chrome: background, header, game box (empty), focus
 * readout, legends, and all virtual buttons with their current state. */
void ui_draw_play_chrome(game_framebuffer_t *fb, const emu_system_t *system,
                         const emu_pad_t *pad);

/* Fast partial overlay for the tilt-mode D-pad and center spirit-level bubble. */
void ui_draw_tilt_dpad(game_framebuffer_t *fb, const emu_pad_t *pad);

/* Overlay the core's RGB565 framebuffer centered in the 320x288 game box,
 * with the largest integer scale that fits (GB 160x144 -> x2, NES 256x240 -> x1). */
void ui_draw_game_pixels(game_framebuffer_t *fb, const uint16_t *pixels,
                         int width, int height, int stride);

void ui_draw_pause_menu(game_framebuffer_t *fb, unsigned selected,
                        const char *status);

void ui_draw_slots(game_framebuffer_t *fb, bool saving, unsigned selected,
                   const emu_slot_info_t slots[EMU_SAVE_SLOTS],
                   const char *status);

void ui_draw_settings(game_framebuffer_t *fb, const ui_settings_view_t *view);
void ui_draw_audio_status(game_framebuffer_t *fb, const char *status);

void ui_draw_error(game_framebuffer_t *fb, const char *message);
