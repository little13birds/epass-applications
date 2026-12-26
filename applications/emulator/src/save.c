#define _POSIX_C_SOURCE 200809L

#include "save.h"
#include "epass_paths.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define EMU_STATE_MAGIC 0x53535045u /* "EPSS" */
#define EMU_STATE_VERSION 1u

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t system_id;
    uint32_t data_size;
    uint32_t crc32;
    uint32_t reserved;
} emu_state_hdr_t;

static void mkdir_p(const char *path)
{
    if (!path || !*path)
        return;
    char tmp[768];
    int n = snprintf(tmp, sizeof(tmp), "%s", path);
    if (n <= 0 || (size_t)n >= sizeof(tmp))
        return;
    for (char *p = tmp + 1; *p; ++p) {
        if (*p == '/') {
            *p = '\0';
            (void)mkdir(tmp, 0755);
            *p = '/';
        }
    }
    (void)mkdir(tmp, 0755);
}

static bool ensure_parent_dir(const char *file_path)
{
    if (!file_path || !*file_path)
        return false;
    char dir[768];
    int n = snprintf(dir, sizeof(dir), "%s", file_path);
    if (n <= 0 || (size_t)n >= sizeof(dir))
        return false;
    char *slash = strrchr(dir, '/');
    if (!slash || slash == dir)
        return true;
    *slash = '\0';
    mkdir_p(dir);
    struct stat st;
    return stat(dir, &st) == 0 && S_ISDIR(st.st_mode);
}

static bool write_atomic(const char *path, const void *hdr, size_t hdr_len,
                         const void *data, size_t data_len)
{
    if (!ensure_parent_dir(path))
        return false;
    char tmp[800];
    int n = snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    if (n <= 0 || (size_t)n >= sizeof(tmp))
        return false;
    FILE *f = fopen(tmp, "wb");
    if (!f)
        return false;
    bool ok = true;
    if (hdr && hdr_len && fwrite(hdr, 1, hdr_len, f) != hdr_len)
        ok = false;
    if (ok && data && data_len && fwrite(data, 1, data_len, f) != data_len)
        ok = false;
    if (ok && fflush(f) != 0)
        ok = false;
    if (ok && fsync(fileno(f)) != 0)
        ok = false;
    if (fclose(f) != 0)
        ok = false;
    if (!ok) {
        (void)unlink(tmp);
        return false;
    }
    if (rename(tmp, path) != 0) {
        (void)unlink(tmp);
        return false;
    }
    return true;
}

uint32_t emu_save_crc32(const void *data, size_t size)
{
    const uint8_t *p = (const uint8_t *)data;
    uint32_t crc = 0xffffffffu;
    for (size_t i = 0; i < size; ++i) {
        crc ^= p[i];
        for (int b = 0; b < 8; ++b)
            crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
    }
    return crc ^ 0xffffffffu;
}

bool emu_save_is_blank(const void *data, size_t size)
{
    if (!data || !size)
        return true;
    const uint8_t *p = (const uint8_t *)data;
    uint8_t first = p[0];
    if (first != 0x00u && first != 0xffu)
        return false;
    for (size_t i = 1; i < size; ++i) {
        if (p[i] != first)
            return false;
    }
    return true;
}

bool emu_save_config_load_ex(const char *rom_root, emu_config_t *cfg_out)
{
    (void)rom_root;
    if (!cfg_out)
        return false;
    char path[768];
    if (!epass_config_path("emulator", "config.ini", path, sizeof(path), false))
        return false;
    FILE *f = fopen(path, "r");
    if (!f)
        return false;
    char line[128];
    bool got = false;
    while (fgets(line, sizeof(line), f)) {
        if (!strncmp(line, "volume=", 7)) {
            char *end = NULL;
            long v = strtol(line + 7, &end, 10);
            if (end != line + 7 && v >= 0 && v <= 100) {
                cfg_out->volume = (unsigned)v;
                got = true;
            }
        } else if (!strncmp(line, "tilt_dpad=", 10)) {
            char *end = NULL;
            long v = strtol(line + 10, &end, 10);
            if (end != line + 10 && (v == 0 || v == 1)) {
                cfg_out->tilt_dpad = (v != 0);
                got = true;
            }
        } else if (!strncmp(line, "tilt_sens=", 10)) {
            char *end = NULL;
            long v = strtol(line + 10, &end, 10);
            if (end != line + 10 && v >= 0 && v <= 4) {
                cfg_out->tilt_sens = (uint8_t)v;
                got = true;
            }
        } else if (!strncmp(line, "frameskip=", 10)) {
            char *end = NULL;
            long v = strtol(line + 10, &end, 10);
            if (end != line + 10 && v >= 0 && v <= 3) {
                cfg_out->frameskip = (uint8_t)v;
                got = true;
            }
        }
    }
    fclose(f);
    return got;
}

bool emu_save_config_save_ex(const char *rom_root, const emu_config_t *cfg)
{
    (void)rom_root;
    if (!cfg)
        return false;
    unsigned volume = cfg->volume > 100u ? 100u : cfg->volume;
    unsigned sens = cfg->tilt_sens <= 4u ? cfg->tilt_sens : 2u;
    unsigned fs = cfg->frameskip <= 3u ? cfg->frameskip : 0u;
    char path[768];
    if (!epass_config_path("emulator", "config.ini", path, sizeof(path), true))
        return false;
    char body[160];
    int blen = snprintf(body, sizeof(body),
                        "volume=%u\ntilt_dpad=%u\ntilt_sens=%u\nframeskip=%u\n",
                        volume, cfg->tilt_dpad ? 1u : 0u, sens, fs);
    if (blen <= 0 || (size_t)blen >= sizeof(body))
        return false;
    return write_atomic(path, NULL, 0, body, (size_t)blen);
}

bool emu_save_config_load(const char *rom_root, unsigned *volume_out)
{
    if (!volume_out)
        return false;
    emu_config_t cfg = {.volume = *volume_out, .tilt_dpad = false, .tilt_sens = 2u};
    bool ok = emu_save_config_load_ex(rom_root, &cfg);
    *volume_out = cfg.volume;
    return ok;
}

bool emu_save_config_save(const char *rom_root, unsigned volume)
{
    emu_config_t cfg = {.volume = volume, .tilt_dpad = false, .tilt_sens = 2u};
    /* Preserve existing tilt settings when callers only update volume. */
    (void)emu_save_config_load_ex(rom_root, &cfg);
    cfg.volume = volume;
    return emu_save_config_save_ex(rom_root, &cfg);
}

bool emu_save_rom_stem(const char *rom_path, char *out, size_t out_size)
{
    if (!rom_path || !*rom_path || !out || out_size < 2)
        return false;
    const char *base = strrchr(rom_path, '/');
    base = base ? base + 1 : rom_path;
    const char *dot = strrchr(base, '.');
    size_t len = (dot && dot > base) ? (size_t)(dot - base) : strlen(base);
    if (!len)
        return false;
    if (len >= out_size)
        len = out_size - 1;
    memcpy(out, base, len);
    out[len] = '\0';
    for (size_t i = 0; i < len; ++i) {
        unsigned char c = (unsigned char)out[i];
        if (c < 0x20 || c == '/' || c == '\\' || c == ':' || c == '*' ||
            c == '?' || c == '"' || c == '<' || c == '>' || c == '|')
            out[i] = '_';
    }
    return true;
}

bool emu_save_sram_path(const char *rom_root, const emu_system_t *sys,
                        const char *rom_path, char *out, size_t out_size)
{
    (void)rom_root;
    if (!sys || !rom_path || !out || !out_size)
        return false;
    char stem[220], rel[320];
    if (!emu_save_rom_stem(rom_path, stem, sizeof(stem)))
        return false;
    int n = snprintf(rel, sizeof(rel), "saves/%s/%s.sav", sys->folder, stem);
    if (n <= 0 || (size_t)n >= sizeof(rel))
        return false;
    return epass_config_path("emulator", rel, out, out_size, false);
}

bool emu_save_sram_load(emu_core_t *core, const char *path,
                        uint32_t *crc_out, bool *loaded_out)
{
    if (loaded_out)
        *loaded_out = false;
    if (!core || !path || !*path)
        return false;
    size_t cap = 0;
    uint8_t *sram = (uint8_t *)emu_core_sram_data(core, &cap);
    if (!sram || !cap)
        return false;
    FILE *f = fopen(path, "rb");
    if (!f) {
        if (crc_out)
            *crc_out = emu_save_crc32(sram, cap);
        return true;
    }
    size_t got = fread(sram, 1, cap, f);
    int ferr = ferror(f);
    fclose(f);
    if (ferr)
        return false;
    if (crc_out)
        *crc_out = emu_save_crc32(sram, cap);
    if (loaded_out && got > 0)
        *loaded_out = true;
    return true;
}

bool emu_save_sram_store(const emu_core_t *core, const char *path,
                         uint32_t *last_crc, bool force_write,
                         bool *wrote_out)
{
    if (wrote_out)
        *wrote_out = false;
    if (!core || !path || !*path)
        return false;
    size_t cap = 0;
    const uint8_t *sram = (const uint8_t *)emu_core_sram_data((emu_core_t *)core, &cap);
    if (!sram || !cap)
        return true;
    if (!force_write && emu_save_is_blank(sram, cap))
        return true;
    uint32_t crc = emu_save_crc32(sram, cap);
    if (!force_write && last_crc && crc == *last_crc)
        return true;
    if (!write_atomic(path, NULL, 0, sram, cap))
        return false;
    if (last_crc)
        *last_crc = crc;
    if (wrote_out)
        *wrote_out = true;
    return true;
}

bool emu_save_state_path(const char *rom_root, const emu_system_t *sys,
                         const char *rom_path, unsigned slot,
                         char *out, size_t out_size)
{
    (void)rom_root;
    if (!sys || !rom_path || slot >= EMU_SAVE_SLOTS || !out || !out_size)
        return false;
    char stem[220], rel[320];
    if (!emu_save_rom_stem(rom_path, stem, sizeof(stem)))
        return false;
    int n = snprintf(rel, sizeof(rel), "states/%s/%s.slot%u.state",
                     sys->folder, stem, slot + 1u);
    if (n <= 0 || (size_t)n >= sizeof(rel))
        return false;
    return epass_config_path("emulator", rel, out, out_size, false);
}

void emu_save_state_inspect(const char *rom_root, const emu_system_t *sys,
                            const char *rom_path, emu_slot_info_t slots[EMU_SAVE_SLOTS])
{
    memset(slots, 0, sizeof(emu_slot_info_t) * EMU_SAVE_SLOTS);
    if (!rom_root || !sys || !rom_path)
        return;
    for (unsigned i = 0; i < EMU_SAVE_SLOTS; ++i) {
        char path[768];
        if (!emu_save_state_path(rom_root, sys, rom_path, i, path, sizeof(path)))
            continue;
        struct stat st;
        if (stat(path, &st) != 0 || !S_ISREG(st.st_mode))
            continue;
        FILE *f = fopen(path, "rb");
        if (!f)
            continue;
        emu_state_hdr_t hdr;
        if (fread(&hdr, 1, sizeof(hdr), f) == sizeof(hdr) &&
            hdr.magic == EMU_STATE_MAGIC && hdr.version == EMU_STATE_VERSION &&
            hdr.system_id == (uint32_t)sys->id &&
            hdr.data_size > 0 && hdr.data_size <= EMU_SAVE_MAX_STATE_BYTES &&
            (uint64_t)st.st_size == (uint64_t)sizeof(hdr) + (uint64_t)hdr.data_size) {
            slots[i].exists = true;
            slots[i].state_bytes = hdr.data_size;
            slots[i].mtime = (int64_t)st.st_mtime;
        }
        fclose(f);
    }
}

bool emu_save_state_write(const emu_core_t *core, const emu_system_t *sys,
                          const char *rom_root, const char *rom_path,
                          unsigned slot, char *err, size_t err_size)
{
    if (err && err_size)
        err[0] = '\0';
    if (!core || !sys || !rom_root || !rom_path || slot >= EMU_SAVE_SLOTS) {
        if (err && err_size) snprintf(err, err_size, "INVALID SLOT");
        return false;
    }
    size_t sz = emu_core_serialize_size(core);
    if (!sz || sz > EMU_SAVE_MAX_STATE_BYTES) {
        if (err && err_size) snprintf(err, err_size, "STATE UNSUPPORTED");
        return false;
    }
    uint8_t *buf = malloc(sz);
    if (!buf) {
        if (err && err_size) snprintf(err, err_size, "OUT OF MEMORY");
        return false;
    }
    bool ok = emu_core_serialize(core, buf, sz);
    if (!ok) {
        free(buf);
        if (err && err_size) snprintf(err, err_size, "CORE SAVE FAILED");
        return false;
    }
    char path[768];
    if (!emu_save_state_path(rom_root, sys, rom_path, slot, path, sizeof(path))) {
        free(buf);
        if (err && err_size) snprintf(err, err_size, "PATH TOO LONG");
        return false;
    }
    emu_state_hdr_t hdr = {
        .magic = EMU_STATE_MAGIC,
        .version = EMU_STATE_VERSION,
        .system_id = (uint32_t)sys->id,
        .data_size = (uint32_t)sz,
        .crc32 = emu_save_crc32(buf, sz),
        .reserved = 0u,
    };
    ok = write_atomic(path, &hdr, sizeof(hdr), buf, sz);
    free(buf);
    if (!ok && err && err_size)
        snprintf(err, err_size, "WRITE FAILED");
    return ok;
}

bool emu_save_state_read(emu_core_t *core, const emu_system_t *sys,
                         const char *rom_root, const char *rom_path,
                         unsigned slot, char *err, size_t err_size)
{
    if (err && err_size)
        err[0] = '\0';
    if (!core || !sys || !rom_root || !rom_path || slot >= EMU_SAVE_SLOTS) {
        if (err && err_size) snprintf(err, err_size, "INVALID SLOT");
        return false;
    }
    char path[768];
    if (!emu_save_state_path(rom_root, sys, rom_path, slot, path, sizeof(path))) {
        if (err && err_size) snprintf(err, err_size, "PATH TOO LONG");
        return false;
    }
    FILE *f = fopen(path, "rb");
    if (!f) {
        if (err && err_size) snprintf(err, err_size, "SLOT IS EMPTY");
        return false;
    }
    emu_state_hdr_t hdr;
    if (fread(&hdr, 1, sizeof(hdr), f) != sizeof(hdr) ||
        hdr.magic != EMU_STATE_MAGIC || hdr.version != EMU_STATE_VERSION ||
        hdr.system_id != (uint32_t)sys->id ||
        !hdr.data_size || hdr.data_size > EMU_SAVE_MAX_STATE_BYTES) {
        fclose(f);
        if (err && err_size) snprintf(err, err_size, "BAD STATE FILE");
        return false;
    }
    uint8_t *buf = malloc(hdr.data_size);
    if (!buf) {
        fclose(f);
        if (err && err_size) snprintf(err, err_size, "OUT OF MEMORY");
        return false;
    }
    size_t got = fread(buf, 1, hdr.data_size, f);
    fclose(f);
    if (got != hdr.data_size || emu_save_crc32(buf, got) != hdr.crc32) {
        free(buf);
        if (err && err_size) snprintf(err, err_size, "CORRUPT STATE");
        return false;
    }
    size_t core_sz = emu_core_serialize_size(core);
    if (core_sz != hdr.data_size) {
        free(buf);
        if (err && err_size) snprintf(err, err_size, "STATE MISMATCH");
        return false;
    }
    bool ok = emu_core_unserialize(core, buf, hdr.data_size);
    free(buf);
    if (!ok && err && err_size)
        snprintf(err, err_size, "CORE LOAD FAILED");
    return ok;
}
