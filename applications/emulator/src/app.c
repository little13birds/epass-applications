#include "app.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio_core.h"
#include "ui.h"

static void copy_str(char *dst, size_t size, const char *src)
{
    if (!dst || !size)
        return;
    if (!src)
        src = "";
    snprintf(dst, size, "%s", src);
}

const emu_system_t *emu_app_system(const emu_app_t *app)
{
    if (!app)
        return NULL;
    return emu_system_get(app->system_index);
}

static void audio_sink(void *userdata, const int16_t *stereo, size_t frames)
{
    emu_audio_push((emu_audio_t *)userdata, stereo, frames);
}

static void attach_audio(emu_app_t *app, emu_core_t *core)
{
    unsigned rate = (unsigned)(emu_core_audio_rate(core) + 0.5);
    if (!rate)
        rate = EMU_AUDIO_RATE;
    if (!app->audio) {
        app->audio = emu_audio_open(rate);
        if (!app->audio)
            return;
    } else {
        emu_audio_set_source_rate(app->audio, rate);
    }
    emu_audio_set_volume(app->audio, app->volume);
    emu_core_set_audio_sink(core, audio_sink, app->audio);
    emu_audio_set_paused(app->audio, false);
}

static void sync_tilt_hardware(emu_app_t *app, bool recenter);

bool emu_app_init(emu_app_t *app, const char *rom_root, const char *core_dir)
{
    if (!app)
        return false;
    memset(app, 0, sizeof(*app));
    copy_str(app->rom_root, sizeof(app->rom_root),
             rom_root && *rom_root ? rom_root : "/sd/rom");
    copy_str(app->core_dir, sizeof(app->core_dir),
             core_dir && *core_dir ? core_dir : ".");
    app->running = true;
    app->mode = EMU_APP_SYSTEMS;
    app->system_index = EMU_SYSTEM_GB;
    app->system_menu_selected = 0;
    app->settings_return = EMU_APP_SYSTEMS;
    app->settings_selected = UI_SET_VOLUME;
    app->settings_editing = false;
    app->volume = EMU_AUDIO_DEFAULT_VOLUME;
    app->tilt_dpad = false;
    app->tilt_sens = EMU_TILT_SENS_DEFAULT;
    app->frameskip = 0u;
    {
        emu_config_t cfg = {
            .volume = app->volume,
            .tilt_dpad = app->tilt_dpad,
            .tilt_sens = app->tilt_sens,
            .frameskip = app->frameskip,
        };
        (void)emu_save_config_load_ex(app->rom_root, &cfg);
        app->volume = cfg.volume;
        app->tilt_dpad = cfg.tilt_dpad;
        app->tilt_sens = cfg.tilt_sens < EMU_TILT_SENS_COUNT
                             ? cfg.tilt_sens : EMU_TILT_SENS_DEFAULT;
        app->frameskip = cfg.frameskip <= 3u ? cfg.frameskip : 0u;
    }
    if (!emu_system_get(app->system_index))
        return false;
    if (app->tilt_dpad)
        sync_tilt_hardware(app, true);
    return true;
}

static void save_app_config(const emu_app_t *app)
{
    emu_config_t cfg = {
        .volume = app->volume,
        .tilt_dpad = app->tilt_dpad,
        .tilt_sens = app->tilt_sens,
        .frameskip = app->frameskip,
    };
    (void)emu_save_config_save_ex(app->rom_root, &cfg);
}

static void sync_tilt_hardware(emu_app_t *app, bool recenter)
{
    if (app->tilt_dpad) {
        if (!app->tilt.open)
            (void)emu_tilt_open(&app->tilt);
        else if (recenter)
            emu_tilt_recenter(&app->tilt);
    } else if (app->tilt.open) {
        emu_tilt_close(&app->tilt);
    }
    emu_pad_set_tilt_mode(&app->pad, app->tilt_dpad);
    app->chrome_valid = false;
}

static void save_sram_if_dirty(emu_app_t *app)
{
    if (!app || !app->core || !app->active_sram_path[0])
        return;
    bool wrote = false;
    if (emu_save_sram_store(app->core, app->active_sram_path, &app->sram_crc,
                            false, &wrote) && wrote) {
        copy_str(app->menu_status, sizeof(app->menu_status), "SRAM SAVED");
    }
}

void emu_app_deinit(emu_app_t *app)
{
    if (!app)
        return;
    save_sram_if_dirty(app);
    save_app_config(app);
    emu_tilt_close(&app->tilt);
    if (app->audio) {
        emu_audio_set_paused(app->audio, true);
        emu_audio_close(app->audio);
        app->audio = NULL;
    }
    if (app->core)
        emu_core_close(app->core);
    app->core = NULL;
    app->active_rom_path[0] = '\0';
    app->active_sram_path[0] = '\0';
    emu_rom_list_close(&app->roms);
    free(app->chrome_cache);
    app->chrome_cache = NULL;
    app->chrome_valid = false;
}

static bool ensure_visible(emu_app_t *app)
{
    size_t count = app->roms.opened ? app->roms.files.count : 0;
    if (!count) {
        app->rom_selected = 0;
        app->rom_scroll = 0;
        return false;
    }
    if (app->rom_selected >= count)
        app->rom_selected = count - 1;
    size_t old_scroll = app->rom_scroll;
    size_t rows = UI_ROM_VISIBLE_ROWS;
    if (app->rom_selected < app->rom_scroll)
        app->rom_scroll = app->rom_selected;
    else if (app->rom_selected >= app->rom_scroll + rows)
        app->rom_scroll = app->rom_selected - rows + 1;
    size_t max_scroll = count > rows ? count - rows : 0;
    if (app->rom_scroll > max_scroll)
        app->rom_scroll = max_scroll;
    return old_scroll != app->rom_scroll;
}

static void open_rom_list(emu_app_t *app)
{
    const emu_system_t *sys = emu_app_system(app);
    emu_rom_list_close(&app->roms);
    app->roms_opened = false;
    app->roms_error = 0;
    app->rom_selected = 0;
    app->rom_scroll = 0;
    app->mode = EMU_APP_ROMS;
    if (!sys) {
        app->roms_error = EINVAL;
        return;
    }
    if (emu_rom_list_open(&app->roms, sys, app->rom_root))
        app->roms_opened = true;
    else
        app->roms_error = app->roms.error ? app->roms.error : EIO;
}

static void release_core(emu_app_t *app)
{
    save_sram_if_dirty(app);
    if (app->audio)
        emu_audio_set_paused(app->audio, true);
    if (app->core)
        emu_core_close(app->core);
    app->core = NULL;
    app->active_rom_path[0] = '\0';
    app->active_sram_path[0] = '\0';
    app->menu_status[0] = '\0';
    app->sram_crc = 0;
    app->pad = (emu_pad_t){0};
    app->chrome_valid = false;
}

static void enter_error(emu_app_t *app, const char *message)
{
    release_core(app);
    copy_str(app->error, sizeof(app->error),
             message && *message ? message : "Rom load failed");
    app->mode = EMU_APP_ERROR;
}

static bool start_selected_rom(emu_app_t *app, bool confirm_down)
{
    const emu_system_t *sys = emu_app_system(app);
    if (!sys || !app->roms_opened || !app->roms.files.count)
        return false;
    if (app->rom_selected >= app->roms.files.count)
        return false;

    char rom_path[768];
    if (!emu_rom_list_path(&app->roms, app->rom_selected, rom_path,
                           sizeof(rom_path))) {
        enter_error(app, "Cannot build path for selected ROM");
        return false;
    }
    char core_path[640];
    int n = snprintf(core_path, sizeof(core_path), "%s/%s", app->core_dir,
                     sys->core_file);
    if (n < 0 || (size_t)n >= sizeof(core_path)) {
        enter_error(app, "Core path is too long");
        return false;
    }

    char error[200];
    error[0] = '\0';
    emu_core_t *core = emu_core_open(sys, core_path, rom_path, error,
                                     sizeof(error));
    if (!core) {
        enter_error(app, error[0] ? error : "Core failed to load ROM");
        return false;
    }
    app->core = core;
    copy_str(app->active_rom_path, sizeof(app->active_rom_path), rom_path);
    app->active_sram_path[0] = '\0';
    app->sram_crc = 0;
    app->menu_status[0] = '\0';
    if (emu_save_sram_path(app->rom_root, sys, rom_path,
                           app->active_sram_path,
                           sizeof(app->active_sram_path))) {
        bool loaded = false;
        if (emu_save_sram_load(core, app->active_sram_path,
                               &app->sram_crc, &loaded) && loaded) {
            copy_str(app->menu_status, sizeof(app->menu_status), "SRAM LOADED");
        }
    }
    if (!emu_pad_init(&app->pad, sys->buttons)) {
        enter_error(app, "Invalid virtual pad button mask");
        return false;
    }
    sync_tilt_hardware(app, true);
    emu_core_set_frameskip(core, app->frameskip);
    attach_audio(app, core);
    /* Physical 3 selected this ROM; it must be released before it may press
     * a virtual button. This is the anti-phantom-press boundary. */
    emu_pad_sync(&app->pad, confirm_down);
    app->mode = EMU_APP_PLAYING;
    app->menu_selected = 0;
    app->chrome_valid = false;
    return true;
}

static bool handle_menus_or_lists(emu_app_t *app, const emu_app_input_t *in)
{
    bool changed = false;
    switch (app->mode) {
    case EMU_APP_SYSTEMS: {
        const unsigned total = EMU_SYSTEM_COUNT + 1u;
        if (in->prev) {
            app->system_menu_selected =
                (app->system_menu_selected + total - 1u) % total;
            if (app->system_menu_selected < EMU_SYSTEM_COUNT)
                app->system_index = app->system_menu_selected;
            changed = true;
        }
        if (in->next) {
            app->system_menu_selected =
                (app->system_menu_selected + 1u) % total;
            if (app->system_menu_selected < EMU_SYSTEM_COUNT)
                app->system_index = app->system_menu_selected;
            changed = true;
        }
        if (in->confirm_pressed) {
            if (app->system_menu_selected == EMU_SYSTEM_COUNT) {
                app->settings_return = EMU_APP_SYSTEMS;
                app->settings_selected = UI_SET_VOLUME;
                app->settings_editing = false;
                if (app->tilt_dpad && !app->tilt.open)
                    sync_tilt_hardware(app, true);
                app->mode = EMU_APP_SETTINGS;
            } else {
                open_rom_list(app);
            }
            changed = true;
        } else if (in->back_pressed) {
            app->running = false;
            changed = true;
        }
        break;
    }

    case EMU_APP_SETTINGS:
        if (app->settings_editing) {
            if (in->prev && app->volume > 0u) {
                app->volume = app->volume >= 5u ? app->volume - 5u : 0u;
                if (app->audio)
                    emu_audio_set_volume(app->audio, app->volume);
                changed = true;
            }
            if (in->next && app->volume < 100u) {
                app->volume = app->volume <= 95u ? app->volume + 5u : 100u;
                if (app->audio)
                    emu_audio_set_volume(app->audio, app->volume);
                changed = true;
            }
            if (in->confirm_pressed || in->back_pressed) {
                app->settings_editing = false;
                save_app_config(app);
                changed = true;
            }
            break;
        }
        if (in->prev) {
            app->settings_selected =
                (app->settings_selected + UI_SET_COUNT - 1u) % UI_SET_COUNT;
            changed = true;
        }
        if (in->next) {
            app->settings_selected =
                (app->settings_selected + 1u) % UI_SET_COUNT;
            changed = true;
        }
        if (in->back_pressed) {
            save_app_config(app);
            app->mode = app->settings_return;
            changed = true;
        } else if (in->confirm_pressed) {
            switch ((ui_settings_item_t)app->settings_selected) {
            case UI_SET_VOLUME:
                app->settings_editing = true;
                changed = true;
                break;
            case UI_SET_TILT_DPAD:
                app->tilt_dpad = !app->tilt_dpad;
                sync_tilt_hardware(app, true);
                save_app_config(app);
                changed = true;
                break;
            case UI_SET_TILT_SENS:
                if (app->tilt_dpad) {
                    app->tilt_sens = (uint8_t)((app->tilt_sens + 1u) %
                                               EMU_TILT_SENS_COUNT);
                    save_app_config(app);
                    changed = true;
                }
                break;
            case UI_SET_FRAMESKIP:
                app->frameskip = (uint8_t)((app->frameskip + 1u) % 4u);
                if (app->core)
                    emu_core_set_frameskip(app->core, app->frameskip);
                save_app_config(app);
                changed = true;
                break;
            case UI_SET_BACK:
                save_app_config(app);
                app->mode = app->settings_return;
                changed = true;
                break;
            case UI_SET_COUNT:
                break;
            }
        }
        break;

    case EMU_APP_ROMS: {
        size_t count = app->roms.opened ? app->roms.files.count : 0;
        if (count) {
            if (in->prev) {
                app->rom_selected = (app->rom_selected + count - 1) % count;
                ensure_visible(app);
                changed = true;
            }
            if (in->next) {
                app->rom_selected = (app->rom_selected + 1) % count;
                ensure_visible(app);
                changed = true;
            }
        }
        if (in->confirm_pressed && count) {
            start_selected_rom(app, in->confirm_down);
            changed = true;
        } else if (in->back_pressed) {
            emu_rom_list_close(&app->roms);
            app->roms_opened = false;
            app->mode = EMU_APP_SYSTEMS;
            changed = true;
        }
        break;
    }

    case EMU_APP_ERROR:
        if (in->confirm_pressed || in->back_pressed) {
            app->error[0] = '\0';
            app->mode = EMU_APP_ROMS;
            changed = true;
        }
        break;

    case EMU_APP_PLAYING:
    case EMU_APP_MENU:
    case EMU_APP_SLOTS:
        break;
    }
    return changed;
}

bool emu_app_input(emu_app_t *app, const emu_app_input_t *in)
{
    if (!app || !in)
        return false;
    if (app->mode == EMU_APP_PLAYING) {
        emu_button_t old_focus = app->pad.focus;
        bool old_pressing = app->pad.pressing;
        uint16_t old_buttons = app->pad.buttons;
        uint16_t buttons = 0;
        bool back_requested = false;
        emu_pad_update(&app->pad, in->prev, in->next, in->confirm_down,
                       in->back_pressed, &buttons, &back_requested);
        bool pad_changed = old_focus != app->pad.focus ||
                           old_pressing != app->pad.pressing ||
                           old_buttons != app->pad.buttons;
        if (pad_changed)
            app->chrome_valid = false;
        if (back_requested) {
            app->mode = EMU_APP_MENU;
            app->menu_selected = UI_MENU_CONTINUE;
            if (strcmp(app->menu_status, "SRAM LOADED") != 0)
                app->menu_status[0] = '\0';
            save_sram_if_dirty(app);
            app->chrome_valid = false;
            if (app->audio)
                emu_audio_set_paused(app->audio, true);
            return true;
        }
        return pad_changed;
    }

    if (app->mode == EMU_APP_SLOTS) {
        bool changed = false;
        if (in->prev) {
            app->slot_selected =
                (app->slot_selected + EMU_SAVE_SLOTS - 1u) % EMU_SAVE_SLOTS;
            changed = true;
        }
        if (in->next) {
            app->slot_selected = (app->slot_selected + 1u) % EMU_SAVE_SLOTS;
            changed = true;
        }
        if (in->back_pressed) {
            app->menu_status[0] = '\0';
            app->mode = EMU_APP_MENU;
            return true;
        }
        if (!in->confirm_pressed)
            return changed;
        const emu_system_t *sys = emu_app_system(app);
        char err[64] = "";
        if (app->slot_saving) {
            if (emu_save_state_write(app->core, sys, app->rom_root,
                                     app->active_rom_path, app->slot_selected,
                                     err, sizeof(err))) {
                snprintf(app->menu_status, sizeof(app->menu_status),
                         "SAVED SLOT %u", app->slot_selected + 1u);
                app->mode = EMU_APP_MENU;
            } else {
                copy_str(app->menu_status, sizeof(app->menu_status),
                         err[0] ? err : "SAVE FAILED");
            }
            return true;
        }
        if (emu_save_state_read(app->core, sys, app->rom_root,
                                app->active_rom_path, app->slot_selected,
                                err, sizeof(err))) {
            emu_pad_sync(&app->pad, in->confirm_down);
            sync_tilt_hardware(app, true);
            app->mode = EMU_APP_PLAYING;
            app->chrome_valid = false;
            app->menu_status[0] = '\0';
            if (!app->audio && app->core) {
                attach_audio(app, app->core);
            } else if (app->audio) {
                unsigned rate = (unsigned)(emu_core_audio_rate(app->core) + 0.5);
                if (!rate)
                    rate = EMU_AUDIO_RATE;
                emu_audio_set_source_rate(app->audio, rate);
                emu_audio_set_paused(app->audio, false);
            }
        } else {
            copy_str(app->menu_status, sizeof(app->menu_status),
                     err[0] ? err : "LOAD FAILED");
        }
        return true;
    }

    if (app->mode != EMU_APP_MENU)
        return handle_menus_or_lists(app, in);

    /* Pause menu: core is not run and all virtual buttons are released. */
    bool changed = false;
    if (in->prev) {
        app->menu_selected =
            (app->menu_selected + UI_MENU_COUNT - 1) % UI_MENU_COUNT;
        changed = true;
    }
    if (in->next) {
        app->menu_selected = (app->menu_selected + 1) % UI_MENU_COUNT;
        changed = true;
    }
    if (in->back_pressed) {
        app->mode = EMU_APP_PLAYING;
        emu_pad_sync(&app->pad, in->confirm_down);
        sync_tilt_hardware(app, true);
        app->chrome_valid = false;
        if (!app->audio && app->core)
            attach_audio(app, app->core);
        else if (app->audio)
            emu_audio_set_paused(app->audio, false);
        return true;
    }
    if (!in->confirm_pressed)
        return changed;

    switch ((ui_menu_item_t)app->menu_selected) {
    case UI_MENU_CONTINUE:
        app->mode = EMU_APP_PLAYING;
        emu_pad_sync(&app->pad, in->confirm_down);
        sync_tilt_hardware(app, true);
        app->chrome_valid = false;
        if (!app->audio && app->core)
            attach_audio(app, app->core);
        else if (app->audio)
            emu_audio_set_paused(app->audio, false);
        return true;
    case UI_MENU_SAVE_STATE:
    case UI_MENU_LOAD_STATE:
        app->slot_saving = (app->menu_selected == UI_MENU_SAVE_STATE);
        app->slot_selected = 0;
        app->menu_status[0] = '\0';
        emu_save_state_inspect(app->rom_root, emu_app_system(app),
                               app->active_rom_path, app->slots);
        app->mode = EMU_APP_SLOTS;
        return true;
    case UI_MENU_RESTART:
        emu_pad_sync(&app->pad, in->confirm_down);
        sync_tilt_hardware(app, true);
        emu_core_reset(app->core);
        app->mode = EMU_APP_PLAYING;
        app->chrome_valid = false;
        if (!app->audio && app->core) {
            attach_audio(app, app->core);
        } else if (app->audio) {
            unsigned rate = (unsigned)(emu_core_audio_rate(app->core) + 0.5);
            if (!rate)
                rate = EMU_AUDIO_RATE;
            emu_audio_set_source_rate(app->audio, rate);
            emu_audio_set_paused(app->audio, false);
        }
        return true;
    case UI_MENU_SETTINGS:
        app->settings_return = EMU_APP_MENU;
        app->settings_selected = UI_SET_VOLUME;
        app->settings_editing = false;
        if (app->tilt_dpad && !app->tilt.open)
            sync_tilt_hardware(app, true);
        app->mode = EMU_APP_SETTINGS;
        return true;
    case UI_MENU_EXIT_ROM_LIST:
        release_core(app);
        app->mode = EMU_APP_ROMS;
        return true;
    case UI_MENU_EXIT_APP:
        app->running = false;
        return true;
    case UI_MENU_COUNT:
        break;
    }
    return changed;
}

bool emu_app_poll_tilt(emu_app_t *app, uint32_t now_ms)
{
    if (!app || app->mode != EMU_APP_PLAYING || !app->tilt_dpad)
        return false;
    uint16_t dpad = 0;
    float nx = 0.0f, ny = 0.0f;
    if (!emu_tilt_poll(&app->tilt, now_ms, app->tilt_sens,
                       app->pad.tilt_buttons, &dpad, &nx, &ny))
        return false;
    uint16_t old_dpad = app->pad.tilt_buttons;
    float old_nx = app->pad.tilt_x;
    float old_ny = app->pad.tilt_y;
    emu_pad_set_tilt(&app->pad, nx, ny, dpad);
    if (old_dpad != app->pad.tilt_buttons) {
        /* Status text shows active tilt direction tags; refresh chrome once. */
        app->chrome_valid = false;
        return true;
    }
    return ((int)(old_nx * 20.0f) != (int)(app->pad.tilt_x * 20.0f)) ||
           ((int)(old_ny * 20.0f) != (int)(app->pad.tilt_y * 20.0f));
}

bool emu_app_run_frame(emu_app_t *app)
{
    if (!app || app->mode != EMU_APP_PLAYING || !app->core)
        return false;
    emu_core_run(app->core, app->pad.buttons);
    return true;
}

double emu_app_fps(const emu_app_t *app)
{
    double fps = app && app->core ? emu_core_fps(app->core) : 0.0;
    return fps > 1.0 ? fps : 60.0;
}

static bool cache_compatible(const game_framebuffer_t *fb)
{
    return fb && fb->format == GAME_PIXEL_FORMAT_RGB565 && fb->width == UI_WIDTH &&
           fb->height == UI_HEIGHT && fb->pitch >= UI_WIDTH * 2;
}

static bool chrome_fb_known(const emu_app_t *app, const game_framebuffer_t *fb)
{
    for (unsigned i = 0; i < app->chrome_fb_count; ++i) {
        if (app->chrome_fbs[i] == (const uint16_t *)fb->pixels)
            return true;
    }
    return false;
}

static void chrome_fb_remember(emu_app_t *app, const game_framebuffer_t *fb)
{
    if (app->chrome_fb_count < 2)
        app->chrome_fbs[app->chrome_fb_count++] = (const uint16_t *)fb->pixels;
}

/* allow_reuse: when true, a buffer that already holds this exact chrome
 * generation only needs the dynamic game pixels redrawn. DRM double
 * buffering alternates two addresses, so after the first two frames the
 * steady-state path avoids the full-screen 360x640 chrome copy. Menus draw
 * temporary overlays on the buffer, so they explicitly do not reuse it. */
static void draw_play_base(emu_app_t *app, game_framebuffer_t *fb,
                           bool allow_reuse)
{
    const emu_system_t *sys = emu_app_system(app);
    if (!cache_compatible(fb) || !sys) {
        if (sys)
            ui_draw_play_chrome(fb, sys, &app->pad);
        return;
    }
    if (!app->chrome_cache) {
        app->chrome_cache = malloc((size_t)UI_WIDTH * UI_HEIGHT * 2u);
        app->chrome_valid = false;
    }
    if (app->chrome_cache && !app->chrome_valid) {
        game_framebuffer_t cache_fb = {
            .pixels = (uint32_t *)app->chrome_cache,
            .width = UI_WIDTH,
            .height = UI_HEIGHT,
            .pitch = UI_WIDTH * 2,
            .format = GAME_PIXEL_FORMAT_RGB565,
        };
        ui_draw_play_chrome(&cache_fb, sys, &app->pad);
        app->chrome_valid = true;
        app->chrome_fb_count = 0;
    }
    if (app->chrome_cache && app->chrome_valid) {
        if (!(allow_reuse && chrome_fb_known(app, fb))) {
            for (int y = 0; y < UI_HEIGHT; ++y) {
                memcpy((uint8_t *)fb->pixels + (size_t)y * fb->pitch,
                       app->chrome_cache + (size_t)y * UI_WIDTH,
                       UI_WIDTH * 2u);
            }
            if (allow_reuse)
                chrome_fb_remember(app, fb);
        }
    } else {
        ui_draw_play_chrome(fb, sys, &app->pad);
    }

    if (app->core) {
        int w = 0, h = 0, stride = 0;
        const uint16_t *pixels = emu_core_frame(app->core, &w, &h, &stride);
        if (pixels && w > 0 && h > 0)
            ui_draw_game_pixels(fb, pixels, w, h, stride);
    }
    if (app->pad.tilt_dpad)
        ui_draw_tilt_dpad(fb, &app->pad);
}

void emu_app_render(emu_app_t *app, game_framebuffer_t *fb)
{
    if (!app || !fb)
        return;
    switch (app->mode) {
    case EMU_APP_SYSTEMS:
        ui_draw_systems(fb, app->system_menu_selected, app->volume);
        break;
    case EMU_APP_ROMS:
        ui_draw_roms(fb, emu_app_system(app), &app->roms.files,
                     app->roms_opened, app->roms_error, app->rom_selected,
                     app->rom_scroll);
        break;
    case EMU_APP_PLAYING:
        draw_play_base(app, fb, true);
        break;
    case EMU_APP_MENU:
        /* Overlay must be repainted from pristine chrome on every render. */
        app->chrome_fb_count = 0;
        draw_play_base(app, fb, false);
        ui_draw_pause_menu(fb, app->menu_selected, app->menu_status);
        break;
    case EMU_APP_SLOTS:
        app->chrome_fb_count = 0;
        draw_play_base(app, fb, false);
        ui_draw_slots(fb, app->slot_saving, app->slot_selected, app->slots,
                      app->menu_status);
        break;
    case EMU_APP_SETTINGS: {
        ui_settings_view_t view = {
            .volume = app->volume,
            .tilt_dpad = app->tilt_dpad,
            .tilt_sens = app->tilt_sens,
            .frameskip = app->frameskip,
            .selected = app->settings_selected,
            .editing = app->settings_editing,
            .from_pause = (app->settings_return == EMU_APP_MENU),
            .imu_online = app->tilt.online,
        };
        if (view.from_pause) {
            app->chrome_fb_count = 0;
            draw_play_base(app, fb, false);
        }
        ui_draw_settings(fb, &view);
        ui_draw_audio_status(fb, emu_audio_status(app->audio));
        break;
    }
    case EMU_APP_ERROR:
        ui_draw_error(fb, app->error);
        break;
    }
}
