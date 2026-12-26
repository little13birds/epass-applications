#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core.h"
#include "systems.h"

#define EMU_SAVE_SLOTS 3u
#define EMU_SAVE_MAX_STATE_BYTES (4u * 1024u * 1024u)

typedef struct {
    bool exists;
    uint32_t state_bytes;
    int64_t mtime;
} emu_slot_info_t;

/* Persistence root is /sd/config/emulator (or $EPASS_CONFIG_ROOT/emulator in
 * host tests) so /sd/rom stays strictly ROM-only. */
typedef struct {
    unsigned volume;
    bool tilt_dpad;
    uint8_t tilt_sens;
    uint8_t frameskip; /* 0=off, 1=1, 2=2, 3=auto */
} emu_config_t;

bool emu_save_config_load_ex(const char *rom_root, emu_config_t *cfg_out);
bool emu_save_config_save_ex(const char *rom_root, const emu_config_t *cfg);
bool emu_save_config_load(const char *rom_root, unsigned *volume_out);
bool emu_save_config_save(const char *rom_root, unsigned volume);

/* Compute the ROM basename without extension (UTF-8 safe, sanitized for FAT). */
bool emu_save_rom_stem(const char *rom_path, char *out, size_t out_size);

/* Battery RAM (.sav). Loading copies up to core capacity; saving skips blank
 * (all-0x00 / all-0xFF) buffers and writes atomically via .tmp + rename. */
uint32_t emu_save_crc32(const void *data, size_t size);
bool emu_save_is_blank(const void *data, size_t size);
bool emu_save_sram_path(const char *rom_root, const emu_system_t *sys,
                        const char *rom_path, char *out, size_t out_size);
bool emu_save_sram_load(emu_core_t *core, const char *path,
                        uint32_t *crc_out, bool *loaded_out);
bool emu_save_sram_store(const emu_core_t *core, const char *path,
                         uint32_t *last_crc, bool force_write,
                         bool *wrote_out);

/* Instant save states (3 slots per ROM, header with magic/sys/size/crc32). */
bool emu_save_state_path(const char *rom_root, const emu_system_t *sys,
                         const char *rom_path, unsigned slot,
                         char *out, size_t out_size);
void emu_save_state_inspect(const char *rom_root, const emu_system_t *sys,
                            const char *rom_path, emu_slot_info_t slots[EMU_SAVE_SLOTS]);
bool emu_save_state_write(const emu_core_t *core, const emu_system_t *sys,
                          const char *rom_root, const char *rom_path,
                          unsigned slot, char *err, size_t err_size);
bool emu_save_state_read(emu_core_t *core, const emu_system_t *sys,
                         const char *rom_root, const char *rom_path,
                         unsigned slot, char *err, size_t err_size);
