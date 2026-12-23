#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "systems.h"

/*
 * Project-owned core boundary. libretro is an implementation detail behind
 * this API: the app only speaks virtual-button bitsets and reads a normalized
 * RGB565 frame. A future non-libretro adapter can implement the same boundary.
 */
typedef struct emu_core emu_core_t;

/* Loads one core module and one ROM. virtual button bits follow systems.h.
 * On failure returns NULL and fills error (when provided). */
emu_core_t *emu_core_open(const emu_system_t *system, const char *core_path,
                          const char *rom_path, char *error,
                          size_t error_size);

/* Unload the ROM, deinit/unload module, release every owned allocation. */
void emu_core_close(emu_core_t *core);

/* Advance exactly one emulated frame. Buttons are abstract emu_button_t bits;
 * only one bit is normally set by the virtual pad. Audio is discarded. */
void emu_core_run(emu_core_t *core, uint16_t virtual_buttons);

void emu_core_reset(emu_core_t *core);

/* Valid after the first retro_run video callback. RGB565, stride in pixels. */
const uint16_t *emu_core_frame(const emu_core_t *core, int *width, int *height,
                               int *stride);
double emu_core_fps(const emu_core_t *core);

/* Diagnostics / host tests. */
uint16_t emu_core_map_buttons(const emu_core_t *core, uint16_t virtual_buttons);
uint64_t emu_core_run_count(const emu_core_t *core);
uint64_t emu_core_audio_frame_count(const emu_core_t *core);
unsigned emu_core_video_format(const emu_core_t *core);
