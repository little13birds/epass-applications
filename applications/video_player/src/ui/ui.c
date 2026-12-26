#ifndef VIDEO_DIR
#define VIDEO_DIR "/sd/video"
#endif

#include "ui.h"
#include "config.h"

#include "epass_dialogs.h"
#include "epass_editor.h"
#include "epass_key_indicator.h"
#include "epass_picker.h"
#include "epass_browse_view.h"
#include "epass_browse_model.h"
#include "epass_catalog.h"
#include "epass_timeline.h"
#include "resume.h"
#include "settings.h"
#include "subtitles.h"
#include "epass_volume_overlay.h"
#include "epass_font.h"
#include <limits.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "history.h"
static inline bool vp_cfg_file(const char *name, char *out, size_t cap, bool create_parent)
{
    return epass_config_path("video_player", name, out, cap, create_parent);
}
#define CONFIRM_HOLD_MS EPASS_KEY_HOLD_MS
#define HOLD_MS EPASS_KEY_HOLD_MS
#define REPEAT_MS EPASS_KEY_REPEAT_MS
#define SEEK_IDLE_MS 300u
#define COLOR_BG EPASS_COL_BG_LIST
#define COLOR_ACCENT 0x5aa0ff

enum { HOME_FILES, HOME_HISTORY, HOME_LAST, HOME_SETTINGS, HOME_COUNT };
enum { VP_NAV_HIDDEN = 0, VP_NAV_CONSOLE, VP_NAV_PROGRESS_EDIT };
enum { VP_BTN_PLAY = 0, VP_BTN_SEEK, VP_BTN_SUBS, VP_BTN_ROT, VP_BTN_INFO, VP_BTN_COUNT };

struct vp_ui {
    lv_obj_t *playback_root;
    lv_obj_t *immersive_bar;
    lv_obj_t *subtitle_box, *subtitle;
    lv_obj_t *nav_top_root, *nav_title, *nav_count, *nav_meta;
    lv_obj_t *nav_root, *nav_bar, *nav_cursor_page;
    lv_obj_t *nav_btns[VP_BTN_COUNT], *nav_btn_lbls[VP_BTN_COUNT];
    epass_timeline_t nav_timeline;
    int nav_state, nav_btn, last_angle;
    bool subs_off, nav_cursor_dim;
    bool modal_rebuild_pending;
    uint32_t nav_blink_at;
    char playing_path[PATH_MAX];
    vp_subtitles_t *subtitles;
    const char *cue;
    lv_obj_t *home, *tiles[HOME_COUNT], *home_status;
    unsigned tile;
    bool at_home;
    vp_platform_t *platform;
    mediaplayer_t *mp;
    lv_obj_t *list, *quick, *volume_hint;
    lv_obj_t *status, *strip, *strip_lbl;
    lv_font_t *font, *mini;
    epass_picker_t picker;
    epass_browse_view_t browse;
    epass_browse_model_t browse_model;
    epass_key_indicator_t indicator;
    epass_editor_t choice;
    vp_bookmark_t saved, current;
    lv_obj_t *prompt, *title, *value, *desc;
    bool asking, settings, editing, confirm_down, back_down, scan_failed;
    uint32_t confirm_at, back_at;
    size_t saved_first;
    int option;
    vp_history_t history;
    unsigned subpage, row;
    char info[6][300];
    vp_options_t opts;
    lv_obj_t *option_values[OPT_COUNT];
    epass_volume_overlay_t volume_ui;
    epass_popup_menu_t popup_ui;
    epass_details_t details_ui;
    size_t selected;
    bool playing, external, should_exit, menu, seeking, held_long;
    bool fade_ready, last_playing, last_at_home, last_settings;
    unsigned last_subpage;
    char last_browse_dir[PATH_MAX];
    vp_key_t held;
    uint32_t down_at, repeat_at, seek_at, target, volume_at;
    unsigned volume;
};

static void hide(lv_obj_t *obj, bool hidden)
{
    if (!obj)
        return;
    if (hidden)
        lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
    else
        lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
}

static void show_scene(vp_ui_t *ui)
{
    lv_obj_t *screen = lv_screen_active();
    const char *cur_dir = ui->browse_model.browse_dir;
    bool fade = ui->fade_ready && !ui->playing && !ui->last_playing &&
                ui->platform && ui->platform->display && ui->platform->ui_visible &&
                (ui->last_at_home != ui->at_home ||
                 ui->last_settings != ui->settings ||
                 ui->last_subpage != ui->subpage ||
                 (!ui->at_home && !ui->settings && !ui->subpage &&
                  strcmp(ui->last_browse_dir, cur_dir) != 0));
    if (fade)
        vp_platform_fade(ui->platform, 0, 255, 75);

    ui->menu = ui->playing && (ui->nav_state != VP_NAV_HIDDEN);
    lv_obj_set_style_bg_opa(screen, ui->playing ? LV_OPA_TRANSP : LV_OPA_COVER, 0);

    hide(ui->list, ui->playing || ui->at_home);
    hide(ui->home, !ui->at_home || ui->playing);
    hide(ui->playback_root, !ui->playing);

    if (!ui->playing) {
        hide(ui->subtitle_box, true);
        hide(ui->nav_top_root, true);
        hide(ui->nav_root, true);
        hide(ui->quick, true);
        hide(ui->volume_hint, true);
        vp_platform_show_ui(ui->platform, ui->platform->height);
        if (fade) {
            lv_refr_now(ui->platform->display);
            vp_platform_fade(ui->platform, 255, 0, 75);
        }
        ui->last_playing = false;
        ui->last_at_home = ui->at_home;
        ui->last_settings = ui->settings;
        ui->last_subpage = ui->subpage;
        snprintf(ui->last_browse_dir, sizeof(ui->last_browse_dir), "%s", cur_dir);
        return;
    }

    ui->last_playing = true;
    ui->last_at_home = ui->at_home;
    ui->last_settings = ui->settings;
    ui->last_subpage = ui->subpage;
    snprintf(ui->last_browse_dir, sizeof(ui->last_browse_dir), "%s", cur_dir);

    int lw = vp_platform_logical_width(ui->platform);
    int lh = vp_platform_logical_height(ui->platform);
    bool modal = ui->volume_ui.visible || ui->popup_ui.visible || ui->details_ui.visible;
    bool show_console = (ui->nav_state != VP_NAV_HIDDEN) && !ui->details_ui.visible &&
                        !ui->popup_ui.visible && !ui->volume_ui.visible;
    bool strip = !show_console && !modal && ui->seeking;
    bool vol = !show_console && !modal && !strip && ui->volume_at;
    bool captions = !show_console && !modal && !strip && !ui->subs_off && ui->cue != NULL;

    if (ui->volume_ui.visible && ui->volume_ui.pill) {
        lv_obj_set_width(ui->volume_ui.pill, lw > lh ? 360 * lh / 360 : lv_pct(90));
        epass_volume_overlay_place(&ui->volume_ui, lw > lh ? 14 : lh * 18 / 640);
    }

    hide(ui->immersive_bar, show_console || strip || ui->details_ui.visible);
    hide(ui->subtitle_box, !captions);
    hide(ui->nav_top_root, !show_console);
    hide(ui->nav_root, !show_console);
    hide(ui->quick, !strip);
    hide(ui->volume_hint, !vol);
    vp_platform_show_ui(ui->platform, ui->platform->height);
}

static bool accept_video(const char *name, void *user)
{
    (void)user;
    const char *dot = strrchr(name, '.');
    return dot && !strcasecmp(dot, ".mp4");
}

static const char *file_name(void *context, size_t i)
{
    vp_ui_t *ui = context;
    return ui->browse_model.files.names[i];
}

static const char *file_display_name(void *context, size_t i)
{
    vp_ui_t *ui = context;
    static char text[PATH_MAX];
    epass_browse_display_name(i < ui->browse_model.files.count ? ui->browse_model.files.names[i] : "", text, sizeof text);
    return text;
}

static bool row_is_dir(const vp_ui_t *ui, size_t row)
{
    return ui->browse_model.dir_flags && row < ui->browse_model.files.count && ui->browse_model.dir_flags[row];
}

static epass_browse_tag_t file_row_tag(void *context, size_t i)
{
    vp_ui_t *ui = context;
    return row_is_dir(ui, i) ? EPASS_BROWSE_TAG_DIRECTORY : EPASS_BROWSE_TAG_NONE;
}

static size_t playable_count(const vp_ui_t *ui)
{
    size_t count = 0;
    for (size_t i = 0; i < ui->browse_model.files.count; ++i)
        if (!row_is_dir(ui, i))
            count++;
    return count;
}

static size_t next_playable(const vp_ui_t *ui, size_t row, bool wrap)
{
    for (size_t i = row + 1; i < ui->browse_model.files.count; ++i)
        if (!row_is_dir(ui, i))
            return i;
    if (wrap) {
        for (size_t i = 0; i < row && i < ui->browse_model.files.count; ++i)
            if (!row_is_dir(ui, i))
                return i;
    }
    return SIZE_MAX;
}

/* Rebuild the visible rows for one directory from the in-memory catalog.
 * Row names are root-relative paths; directory rows end in '/' and are only
 * navigation targets. */
static bool view_enter(vp_ui_t *ui, const char *dir_rel)
{
    return epass_browse_model_enter(&ui->browse_model, dir_rel, &ui->selected);
}

static bool view_up(vp_ui_t *ui)
{
    return epass_browse_model_up(&ui->browse_model, &ui->selected);
}

static unsigned get_volume(void *context) { return ((vp_ui_t *)context)->volume; }

static void volume_load(vp_ui_t *ui)
{
    ui->volume = 20;
    char path[512];
    if (!vp_cfg_file("volume", path, sizeof(path), false))
        return;
    FILE *f = fopen(path, "rb");
    if (!f)
        return;
    unsigned v = 20;
    if (fscanf(f, "%u", &v) == 1 && v <= 100u)
        ui->volume = v;
    fclose(f);
}

static void volume_save(const vp_ui_t *ui)
{
    char path[512], buf[16];
    if (!vp_cfg_file("volume", path, sizeof(path), true))
        return;
    int n = snprintf(buf, sizeof(buf), "%u\n", ui->volume > 100u ? 100u : ui->volume);
    if (n > 0)
        (void)epass_replace_file(path, buf, (size_t)n);
}

static void set_volume(void *context, unsigned percent)
{
    vp_ui_t *ui = context;
    ui->volume = percent;
    mediaplayer_set_volume(ui->mp, percent);
}

static void refresh_list(vp_ui_t *ui)
{
    bool zh = ui->font != NULL;
    epass_browse_view_refresh(&ui->browse, ui->browse_model.files.count, ui->selected,
                              file_display_name, file_row_tag, ui);
    char detail[PATH_MAX + sizeof(VIDEO_DIR) + 128] = VIDEO_DIR;
    char here[PATH_MAX + sizeof(VIDEO_DIR)];
    if (ui->browse_model.browse_dir[0])
        snprintf(here, sizeof here, "%s/%s", VIDEO_DIR, ui->browse_model.browse_dir);
    else
        snprintf(here, sizeof here, "%s", VIDEO_DIR);
    if (ui->browse_model.files.count) {
        if (row_is_dir(ui, ui->selected)) {
            size_t children =
                epass_browse_model_child_count(&ui->browse_model, ui->selected);
            snprintf(detail, sizeof detail, zh ? "%s · %zu 项" : "%s · %zu items",
                     here, children);
        } else {
            snprintf(detail, sizeof detail, "%s", here);
        }
    }
    if (ui->browse_model.files.count && !row_is_dir(ui, ui->selected) && ui->saved.ms &&
        !strcmp(ui->saved.name, file_name(ui, ui->selected))) {
        snprintf(detail, sizeof detail,
                 zh ? "上次播放至 %02u:%02u" : "Last position %02u:%02u",
                 ui->saved.ms / 60000, ui->saved.ms / 1000 % 60);
    }
    epass_picker_set_info(&ui->picker,
                          ui->browse_model.files.count ? file_display_name(ui, ui->selected) : "",
                          detail, NULL);
}

static const char *setting_name(void *ctx, size_t i)
{
    return option_name(i, ((vp_ui_t *)ctx)->font != NULL);
}

static void refresh_settings(vp_ui_t *ui)
{
    bool zh = ui->font != NULL;
    epass_picker_refresh(&ui->picker, OPT_COUNT, ui->option, setting_name, ui);
    for (int i = 0; i < OPT_COUNT; i++) {
        const char *v = option_value(i, ui->opts.value[i], zh);
        lv_label_set_text(ui->option_values[i], v);
    }
    lv_label_set_text(ui->picker.subtitle, option_help(ui->option, ui->opts.value[ui->option], zh));
}

static void settings_page(vp_ui_t *ui, bool on)
{
    ui->settings = on;
    for (int i = 0; i < OPT_COUNT; i++)
        hide(ui->option_values[i], !on);
    ui->held = VP_KEY_NONE;
    epass_key_indicator_clear(&ui->indicator);
    if (on) {
        ui->option = OPT_END;
        lv_label_set_text(ui->picker.heading, ui->font ? "视频设置" : "Video settings");
        lv_label_set_text_static(ui->status, "");
        refresh_settings(ui);
    } else {
        ui->picker.first = ui->saved_first;
        lv_label_set_text(ui->picker.heading, ui->font ? "视频播放器" : "Videos");
        lv_label_set_text_static(ui->status, "");
        if (ui->scan_failed)
            lv_label_set_text(ui->status, ui->font ? "无法读取 /sd/video" : "Cannot read /sd/video");
        else if (!ui->browse_model.files.count)
            lv_label_set_text(ui->status, ui->font ? "暂无视频" : "No videos");
        refresh_list(ui);
    }
}

static void refresh_choice(vp_ui_t *ui)
{
    bool zh = ui->font != NULL;
    int i = ui->option, v = ui->choice.value;
    lv_label_set_text_fmt(ui->value, "<  %s  >", option_value(i, v, zh));
    lv_label_set_text(ui->desc, option_help(i, v, zh));
    lv_obj_update_layout(ui->prompt);
    lv_obj_center(ui->prompt);
}

static void edit_option(vp_ui_t *ui)
{
    ui->editing = true;
    int i = ui->option;
    epass_editor_begin(&ui->choice, 0, max_choice[i], ui->opts.value[i], EPASS_EDIT_CHOICE);
    lv_label_set_text(ui->title, option_name(i, ui->font != NULL));
    hide(ui->prompt, false);
    refresh_choice(ui);
}

static void save_option(vp_ui_t *ui)
{
    vp_options_t draft = ui->opts;
    draft.value[ui->option] = ui->choice.value;
    char settings_file[512];
    if (!vp_cfg_file("settings", settings_file, sizeof(settings_file), true) ||
        !options_save(settings_file, &draft)) {
        lv_label_set_text(ui->status, ui->font ? "保存失败，请检查存储卡" : "Cannot save settings");
        return;
    }
    ui->opts = draft;
    lv_label_set_text_static(ui->status, "");
    refresh_settings(ui);
}

static void clear_position(vp_ui_t *ui)
{
    if (!vp_same_file(&ui->current, &ui->saved))
        return;
    char last_file[512];
    if (vp_cfg_file("last", last_file, sizeof(last_file), false) &&
        unlink(last_file) && errno != ENOENT) {
        lv_label_set_text(ui->status, ui->font ? "无法清除播放位置" : "Cannot clear position");
        return;
    }
    ui->saved = (vp_bookmark_t){0};
}

static void remember(vp_ui_t *ui)
{
    if (ui->external || !ui->current.name[0] || ui->opts.value[OPT_RESUME] == RESUME_NEVER)
        return;
    uint32_t pos = mediaplayer_get_position_ms(ui->mp);
    uint32_t duration = mediaplayer_get_duration_ms(ui->mp);
    if (!duration || pos < 5000)
        return;
    if (pos >= duration || duration - pos < 3000) {
        clear_position(ui);
        return;
    }
    ui->current.ms = pos;
    char last_file[512];
    if (vp_cfg_file("last", last_file, sizeof(last_file), true) &&
        vp_bookmark_save(last_file, &ui->current))
        ui->saved = ui->current;
    else
        lv_label_set_text(ui->status, ui->font ? "无法保存播放位置" : "Cannot save position");
}

static void update_console_chrome(vp_ui_t *ui);
static void rebuild_playback_ui(vp_ui_t *ui, int lw, int lh);
static void rebuild_modal_overlays(vp_ui_t *ui, int lw, int lh);
static void sync_playback_rotation(vp_ui_t *ui, bool force);

static void stop_playback(vp_ui_t *ui, bool failed)
{
    ui->held = VP_KEY_NONE;
    ui->confirm_down = ui->back_down = false;
    epass_volume_overlay_hide(&ui->volume_ui);
    epass_popup_menu_close(&ui->popup_ui);
    epass_details_close(&ui->details_ui);
    lv_label_set_text_static(ui->status, "");
    if (!failed)
        remember(ui);
    mediaplayer_stop(ui->mp);
    free(ui->subtitles);
    ui->subtitles = NULL;
    ui->cue = NULL;
    if (!history_save(&ui->history))
        lv_label_set_text(ui->status, ui->font ? "最近播放保存失败" : "History save failed");
    volume_save(ui);
    ui->playing = ui->menu = ui->seeking = false;
    ui->nav_state = VP_NAV_HIDDEN;
    ui->volume_at = 0;
    ui->last_angle = -1;
    vp_platform_set_rotation(ui->platform, 0);
    ui->modal_rebuild_pending = false;
    rebuild_modal_overlays(ui, ui->platform->width, ui->platform->height);
    refresh_list(ui);
    if (ui->external) {
        if (failed)
            fprintf(stderr, "video_player: cannot play %s\n", ui->playing_path);
        ui->should_exit = true;
        return;
    }
    if (failed)
        lv_label_set_text(ui->status, ui->font ? "无法播放此视频" : "Cannot play this video");
    show_scene(ui);
}

static bool start_playback(vp_ui_t *ui, const char *path)
{
    epass_key_indicator_clear(&ui->indicator);
    free(ui->subtitles);
    ui->cue = NULL;
    ui->subs_off = (ui->opts.value[OPT_SUBS] != 0);
    ui->subtitles = ui->subs_off ? NULL : srt_load(path);
    snprintf(ui->playing_path, sizeof ui->playing_path, "%s", path);
    ui->mp->orientation = ui->opts.value[OPT_ROT];
    if (mediaplayer_play_video(ui->mp, path) < 0) {
        stop_playback(ui, true);
        return false;
    }
    lv_label_set_text_static(ui->status, "");
    if (!ui->external) {
        vp_seen_t seen = {.id = ui->current,
                          .duration = mediaplayer_get_duration_ms(ui->mp),
                          .width = ui->mp->display_width,
                          .height = ui->mp->display_height,
                          .frame_us = ui->mp->frame_duration_us};
        history_add(&ui->history, seen);
    } else if (!ui->current.name[0]) {
        const char *base = strrchr(path, '/');
        snprintf(ui->current.name, sizeof ui->current.name, "%s", base ? base + 1 : path);
    }
    ui->playing = true;
    ui->nav_state = VP_NAV_HIDDEN;
    ui->nav_btn = VP_BTN_PLAY;
    ui->menu = ui->seeking = false;
    ui->volume_at = 0;
    ui->last_angle = -1;
    sync_playback_rotation(ui, true);
    unsigned bad_rate = atomic_load(&ui->mp->audio_warn_rate);
    if (bad_rate && ui->volume_hint) {
        lv_label_set_text_fmt(ui->volume_hint,
                              ui->font ? "仅支持 48kHz AAC (%u Hz 静音)"
                                       : "48kHz AAC only (%u Hz muted)",
                              bad_rate);
        ui->volume_at = lv_tick_get() + 2600u;
    }
    show_scene(ui);
    return true;
}

static void open_selected(vp_ui_t *ui, bool confirmed)
{
    if (!ui->browse_model.files.count || ui->selected >= ui->browse_model.files.count)
        return;
    if (row_is_dir(ui, ui->selected)) {
        char dir[PATH_MAX];
        snprintf(dir, sizeof dir, "%s", file_name(ui, ui->selected));
        size_t len = strlen(dir);
        if (len && dir[len - 1] == '/')
            dir[len - 1] = 0;
        if (!view_enter(ui, dir)) {
            lv_label_set_text(ui->status, ui->font ? "无法打开目录" : "Cannot open folder");
            return;
        }
        epass_key_indicator_clear(&ui->indicator);
        lv_label_set_text_static(ui->status, "");
        refresh_list(ui);
        show_scene(ui);
        return;
    }
    char path[PATH_MAX];
    int n = snprintf(path, sizeof path, VIDEO_DIR "/%s", file_name(ui, ui->selected));
    if (n < 0 || n >= (int)sizeof path || !vp_identify(&ui->current, path)) {
        lv_label_set_text(ui->status, ui->font ? "文件已失效，请重新进入" : "File unavailable");
        return;
    }
    bool match = vp_same_file(&ui->current, &ui->saved);
    if (match && !confirmed && ui->opts.value[OPT_RESUME] == RESUME_ASK) {
        epass_editor_begin(&ui->choice, 0, 1, 0, EPASS_EDIT_CHOICE);
        ui->asking = true;
        lv_label_set_text(ui->title, ui->font ? "继续上次播放？" : "Resume video?");
        lv_label_set_text(ui->value, ui->font ? "<  继续播放  >" : "<  Resume  >");
        lv_label_set_text_fmt(ui->desc, "%02u:%02u", ui->saved.ms / 60000,
                              ui->saved.ms / 1000 % 60);
        lv_obj_remove_flag(ui->prompt, LV_OBJ_FLAG_HIDDEN);
        lv_obj_update_layout(ui->prompt);
        lv_obj_center(ui->prompt);
        return;
    }
    if (start_playback(ui, path) && match) {
        if ((confirmed && ui->choice.value == 1) ||
            ui->saved.ms >= mediaplayer_get_duration_ms(ui->mp))
            clear_position(ui);
        else if (mediaplayer_seek_ms(ui->mp, ui->saved.ms) < 0)
            stop_playback(ui, true);
    }
}

static const char *sub_name(void *ctx, size_t i)
{
    vp_ui_t *ui = ctx;
    return ui->subpage == SHOW_HISTORY ? ui->history.rec[i].id.name : ui->info[i];
}

static unsigned sub_count(vp_ui_t *ui)
{
    return ui->subpage == SHOW_HISTORY ? ui->history.count : 6;
}

static void refresh_subpage(vp_ui_t *ui)
{
    bool zh = ui->font != NULL;
    unsigned count = sub_count(ui);
    lv_label_set_text(ui->picker.heading, option_name(ui->subpage, zh));
    epass_picker_refresh(&ui->picker, count, ui->row, sub_name, ui);
    if (ui->subpage == SHOW_HISTORY && count) {
        const vp_seen_t *r = &ui->history.rec[ui->row];
        lv_label_set_text_fmt(ui->picker.subtitle, "%02u:%02u   %u x %u   %u MB",
                              r->duration / 60000, r->duration / 1000 % 60, r->width, r->height,
                              (unsigned)(r->id.bytes / 1048576));
    } else if (ui->subpage == SHOW_INFO)
        lv_label_set_text(ui->picker.subtitle, zh ? "按 3 / 4 返回" : "3 / 4 Back");
    else
        lv_label_set_text(ui->picker.subtitle, count ? (zh ? "确认播放" : "Play")
                                                     : (zh ? "暂无播放记录" : "No history"));
}

static void open_subpage(vp_ui_t *ui, unsigned page)
{
    bool zh = ui->font != NULL;
    if (page == SHOW_INFO) {
        vp_bookmark_t b;
        char path[PATH_MAX];
        if (!ui->browse_model.files.count)
            return;
        if (row_is_dir(ui, ui->selected)) {
            char rel[PATH_MAX], shown[PATH_MAX];
            snprintf(rel, sizeof rel, "%s", file_name(ui, ui->selected));
            size_t rl = strlen(rel);
            if (rl && rel[rl - 1] == '/')
                rel[rl - 1] = 0;
            epass_browse_display_name(rel, shown, sizeof shown);
            size_t children =
                epass_browse_model_child_count(&ui->browse_model, ui->selected);
            char text[1024];
            snprintf(text, sizeof text,
                     zh ? "文件夹:  %.64s\n项目:  %zu 项\n路径:  %s/%.240s"
                        : "Folder:  %.64s\nItems:  %zu\nPath:  %s/%.240s",
                     shown, children, VIDEO_DIR, rel);
            ui->saved_first = ui->picker.first;
            epass_key_indicator_clear(&ui->indicator);
            epass_details_open(&ui->details_ui, zh ? "文件夹详情" : "Folder details", text);
            show_scene(ui);
            return;
        }
        snprintf(path, sizeof path, VIDEO_DIR "/%s", file_name(ui, ui->selected));
        if (!vp_identify(&b, path)) {
            lv_label_set_text(ui->status, zh ? "文件已失效" : "Unavailable");
            return;
        }
        int i = find_seen(&ui->history, b.name);
        vp_seen_t *r =
            i >= 0 && vp_same_file(&b, &ui->history.rec[i].id) ? &ui->history.rec[i] : NULL;
        char text[1024];
        if (r) {
            unsigned fps = r->frame_us ? 10000000u / r->frame_us : 0;
            snprintf(text, sizeof text,
                     zh ? "文件名:  %s\n大小:  %lld KB (%.1f MB)\n时长:  %02u:%02u\n"
                          "分辨率:  %u x %u\n帧率:  %u.%u FPS\n路径:  %s"
                        : "File:  %s\nSize:  %lld KB (%.1f MB)\nDuration:  %02u:%02u\n"
                          "Resolution:  %u x %u\nRate:  %u.%u FPS\nPath:  %s",
                     b.name, b.bytes / 1024, (double)b.bytes / 1048576.0,
                     r->duration / 60000, r->duration / 1000 % 60,
                     r->width, r->height, fps / 10, fps % 10, path);
        } else {
            snprintf(text, sizeof text,
                     zh ? "文件名:  %s\n大小:  %lld KB (%.1f MB)\n时长:  播放后可见\n"
                          "分辨率:  --\n帧率:  --\n路径:  %s"
                        : "File:  %s\nSize:  %lld KB (%.1f MB)\nDuration:  --\n"
                          "Resolution:  --\nRate:  --\nPath:  %s",
                     b.name, b.bytes / 1024, (double)b.bytes / 1048576.0, path);
        }
        ui->saved_first = ui->picker.first;
        epass_key_indicator_clear(&ui->indicator);
        epass_details_open(&ui->details_ui, zh ? "视频详情" : "Details", text);
        show_scene(ui);
        return;
    }
    epass_key_indicator_clear(&ui->indicator);
    ui->subpage = page;
    ui->row = 0;
    for (int i = 0; i < OPT_COUNT; i++)
        hide(ui->option_values[i], true);
    lv_label_set_text_static(ui->status, "");
    refresh_subpage(ui);
}

static void focus_tile(vp_ui_t *ui)
{
    for (unsigned i = 0; i < HOME_COUNT; ++i) {
        bool selected = ui->tile == i;
        lv_obj_set_style_bg_color(ui->tiles[i],
                                  lv_color_hex(selected ? EPASS_COL_TILE_FOCUS : EPASS_COL_TILE),
                                  0);
        lv_obj_set_style_border_width(ui->tiles[i], selected ? 2 : 0, 0);
    }
}

static void show_home(vp_ui_t *ui)
{
    if (!ui->settings && !ui->subpage)
        ui->saved_first = ui->picker.first;
    ui->at_home = true;
    ui->settings = ui->confirm_down = ui->back_down = false;
    ui->held = VP_KEY_NONE;
    ui->subpage = 0;
    epass_popup_menu_close(&ui->popup_ui);
    epass_details_close(&ui->details_ui);
    epass_key_indicator_clear(&ui->indicator);
    lv_label_set_text_static(ui->home_status, "");
    focus_tile(ui);
    show_scene(ui);
}

static void sub_key(vp_ui_t *ui, vp_key_t key, int dir)
{
    unsigned n = sub_count(ui);
    if (dir && n) {
        if (ui->subpage != SHOW_INFO) {
            int next = ((int)ui->row + dir) % (int)n;
            if (next < 0)
                next += (int)n;
            ui->row = (unsigned)next;
            refresh_subpage(ui);
        }
    } else if (key == VP_KEY_BACK || (ui->subpage == SHOW_INFO && key == VP_KEY_ENTER)) {
        if (ui->subpage == SHOW_HISTORY)
            show_home(ui);
        else {
            ui->subpage = 0;
            settings_page(ui, false);
        }
    } else if (key == VP_KEY_ENTER && n) {
        if (ui->subpage == SHOW_HISTORY) {
            vp_bookmark_t *b = &ui->history.rec[ui->row].id;
            char path[PATH_MAX];
            vp_bookmark_t actual;
            snprintf(path, sizeof path, VIDEO_DIR "/%s", b->name);
            if (!vp_identify(&actual, path) || !vp_same_file(b, &actual)) {
                lv_label_set_text(ui->status, ui->font ? "文件已变更" : "File changed");
                return;
            }
            size_t i = 0;
            while (i < ui->browse_model.files.count && strcmp(b->name, file_name(ui, i)))
                ++i;
            if (i == ui->browse_model.files.count) {
                /* History is global to /sd/video; jump to the folder holding
                 * this entry before selecting its row. */
                char dir[PATH_MAX];
                snprintf(dir, sizeof dir, "%s", b->name);
                char *slash = strrchr(dir, '/');
                if (slash)
                    *slash = 0;
                else
                    dir[0] = 0;
                if (!view_enter(ui, dir)) {
                    lv_label_set_text(ui->status, ui->font ? "文件已失效" : "Unavailable");
                    return;
                }
                i = 0;
                while (i < ui->browse_model.files.count && strcmp(b->name, file_name(ui, i)))
                    ++i;
            }
            if (i == ui->browse_model.files.count) {
                lv_label_set_text(ui->status, ui->font ? "文件已失效" : "Unavailable");
                return;
            }
            ui->selected = i;
        }
        ui->subpage = 0;
        settings_page(ui, false);
        open_selected(ui, false);
    }
}

static void home_key(vp_ui_t *ui, vp_key_t key, int dir)
{
    if (dir) {
        ui->tile = (ui->tile + HOME_COUNT + dir) % HOME_COUNT;
        lv_label_set_text_static(ui->home_status, "");
        focus_tile(ui);
    } else if (key == VP_KEY_BACK) {
        ui->should_exit = true;
    } else if (key == VP_KEY_ENTER) {
        if (ui->tile == HOME_LAST) {
            if (ui->opts.value[OPT_RESUME] != RESUME_NEVER && ui->saved.name[0]) {
                for (size_t i = 0; i < ui->history.count; ++i) {
                    if (vp_same_file(&ui->history.rec[i].id, &ui->saved)) {
                        ui->at_home = false;
                        settings_page(ui, false);
                        open_subpage(ui, SHOW_HISTORY);
                        ui->selected = i;
                        sub_key(ui, VP_KEY_ENTER, 0);
                        show_scene(ui);
                        return;
                    }
                }
            }
            if (!ui->history.count) {
                lv_label_set_text(ui->home_status, ui->font ? "暂无播放记录" : "No history");
                return;
            }
        }
        ui->at_home = false;
        settings_page(ui, ui->tile == HOME_SETTINGS);
        if (ui->tile == HOME_HISTORY || ui->tile == HOME_LAST) {
            open_subpage(ui, SHOW_HISTORY);
            if (ui->tile == HOME_LAST)
                sub_key(ui, VP_KEY_ENTER, 0);
        }
        show_scene(ui);
    }
}

static void fmt_mmss(char *buf, size_t cap, uint32_t ms)
{
    snprintf(buf, cap, "%02u:%02u", ms / 60000u, (ms / 1000u) % 60u);
}

static void open_playing_details(vp_ui_t *ui)
{
    bool zh = ui->font != NULL;
    char text[1024];
    uint32_t dur = mediaplayer_get_duration_ms(ui->mp);
    unsigned w = ui->mp->display_width, h = ui->mp->display_height;
    unsigned fps = ui->mp->frame_duration_us ? 10000000u / ui->mp->frame_duration_us : 0;
    int ang = mediaplayer_get_rotation(ui->mp);
    struct stat st;
    long long kb = (ui->playing_path[0] && stat(ui->playing_path, &st) == 0)
                       ? (long long)(st.st_size / 1024)
                       : (long long)(ui->current.bytes / 1024);
    double mb = (double)kb / 1024.0;
    snprintf(text, sizeof text,
             zh ? "文件名:  %s\n大小:  %lld KB (%.1f MB)\n时长:  %02u:%02u\n"
                  "分辨率:  %u x %u\n帧率:  %u.%u FPS\n旋转:  %d°\n字幕:  %s\n路径:  %s"
                : "File:  %s\nSize:  %lld KB (%.1f MB)\nDuration:  %02u:%02u\n"
                  "Resolution:  %u x %u\nRate:  %u.%u FPS\nRotate:  %d deg\nSubs:  %s\nPath:  %s",
             ui->current.name[0] ? ui->current.name : ui->playing_path,
             kb, mb, dur / 60000u, (dur / 1000u) % 60u, w, h, fps / 10u, fps % 10u, ang,
             ui->subtitles ? (ui->subs_off ? (zh ? "已关闭" : "Off") : (zh ? "已加载" : "Loaded"))
                           : (zh ? "无外挂字幕" : "None"),
             ui->playing_path);
    epass_key_indicator_clear(&ui->indicator);
    epass_details_open(&ui->details_ui, zh ? "视频详情" : "Details", text);
    show_scene(ui);
}

static void update_console_chrome(vp_ui_t *ui)
{
    if (!ui->playback_root || !ui->nav_top_root || !ui->nav_root)
        return;
    bool zh = ui->font != NULL;
    bool is_paused = mediaplayer_get_paused(ui->mp);
    uint32_t dur = mediaplayer_get_duration_ms(ui->mp);
    uint32_t pos = mediaplayer_get_position_ms(ui->mp);
    uint32_t shown_pos = (ui->nav_state == VP_NAV_PROGRESS_EDIT || ui->seeking) ? ui->target : pos;
    char tbuf[32], dbuf[32], count[80], meta[96];
    fmt_mmss(tbuf, sizeof tbuf, shown_pos);
    fmt_mmss(dbuf, sizeof dbuf, dur);
    snprintf(count, sizeof count, "%s / %s", tbuf, dbuf);
    if (ui->current.name[0] && strcmp(lv_label_get_text(ui->nav_title), ui->current.name) != 0)
        lv_label_set_text(ui->nav_title, ui->current.name);
    if (strcmp(lv_label_get_text(ui->nav_count), count) != 0)
        lv_label_set_text(ui->nav_count, count);

    unsigned fps = ui->mp->frame_duration_us ? 10000000u / ui->mp->frame_duration_us : 0;
    int ang = mediaplayer_get_rotation(ui->mp);
    snprintf(meta, sizeof meta,
             zh ? "%s%ux%u · %u.%u FPS · %d° · 字幕%s"
                : "%s%ux%u · %u.%u FPS · %d° · SRT %s",
             is_paused ? (zh ? "[已暂停] " : "[PAUSED] ") : "",
             ui->mp->display_width, ui->mp->display_height, fps / 10u, fps % 10u, ang,
             !ui->subtitles ? (zh ? "无" : "N/A") : ui->subs_off ? (zh ? "关" : "Off") : (zh ? "开" : "On"));
    if (strcmp(lv_label_get_text(ui->nav_meta), meta) != 0)
        lv_label_set_text(ui->nav_meta, meta);

    /* Blue bar holds actual playing position; white cursor previews seek target. */
    int real_permille = dur ? (int)((uint64_t)pos * 1000u / dur) : 0;
    lv_bar_set_value(ui->nav_bar, real_permille, LV_ANIM_OFF);
    bool editing = (ui->nav_state == VP_NAV_PROGRESS_EDIT);
    epass_timeline_update(&ui->nav_timeline, dur, ui->target, editing, ui->nav_cursor_dim, false, 0, 0);
    if (editing && dur) {
        lv_area_t r;
        lv_obj_get_coords(ui->nav_timeline.view, &r);
        int32_t cx = epass_timeline_x(&r, ui->target, dur);
        int lw = vp_platform_logical_width(ui->platform);
        int bw = lv_obj_get_width(ui->nav_cursor_page);
        int32_t lx = cx - bw / 2;
        if (lx < 6) lx = 6;
        if (lx + bw > lw - 6) lx = lw - 6 - bw;
        lv_label_set_text(ui->nav_cursor_page, tbuf);
        lv_obj_set_x(ui->nav_cursor_page, lx);
        hide(ui->nav_cursor_page, false);
    } else {
        hide(ui->nav_cursor_page, true);
    }

    const char *lbl_zh[VP_BTN_COUNT] = {
        is_paused ? "播放" : "暂停", "进度",
        ui->subs_off ? "字幕关" : "字幕开", "旋转", "详情"
    };
    const char *lbl_en[VP_BTN_COUNT] = {
        is_paused ? "Play" : "Pause", "Seek",
        ui->subs_off ? "SubOff" : "SubOn", "Rotate", "Info"
    };
    for (int i = 0; i < VP_BTN_COUNT; ++i) {
        const char *txt = zh ? lbl_zh[i] : lbl_en[i];
        if (strcmp(lv_label_get_text(ui->nav_btn_lbls[i]), txt) != 0)
            lv_label_set_text(ui->nav_btn_lbls[i], txt);
        bool focused = (ui->nav_state == VP_NAV_CONSOLE && i == ui->nav_btn);
        lv_obj_set_style_bg_color(ui->nav_btns[i],
                                  lv_color_hex(focused ? EPASS_COL_BTN_FOCUS : EPASS_COL_BTN), 0);
        lv_obj_set_style_bg_opa(ui->nav_btns[i], LV_OPA_90, 0);
        lv_obj_set_style_border_width(ui->nav_btns[i], focused ? 2 : 0, 0);
        lv_obj_set_style_border_color(ui->nav_btns[i], lv_color_hex(EPASS_COL_ACCENT), 0);
    }
}

static void update_progress(vp_ui_t *ui)
{
    uint32_t duration = mediaplayer_get_duration_ms(ui->mp);
    uint32_t pos = ui->seeking ? ui->target : mediaplayer_get_position_ms(ui->mp);
    int value = duration ? (int)((uint64_t)pos * 1000u / duration) : 0;
    if (ui->immersive_bar)
        lv_bar_set_value(ui->immersive_bar,
                         duration ? (int)((uint64_t)mediaplayer_get_position_ms(ui->mp) * 1000u / duration) : 0,
                         LV_ANIM_OFF);
    if (ui->nav_state != VP_NAV_HIDDEN) {
        update_console_chrome(ui);
    } else if (ui->seeking && ui->strip) {
        char tbuf[32];
        fmt_mmss(tbuf, sizeof tbuf, ui->target);
        lv_bar_set_value(ui->strip, value, LV_ANIM_OFF);
        if (ui->strip_lbl)
            lv_label_set_text(ui->strip_lbl, tbuf);
    }
}

static void toggle_subs(vp_ui_t *ui)
{
    ui->subs_off = !ui->subs_off;
    if (!ui->subs_off && !ui->subtitles && ui->playing_path[0])
        ui->subtitles = srt_load(ui->playing_path);
    ui->cue = NULL;
}

static void rebuild_modal_overlays(vp_ui_t *ui, int lw, int lh)
{
    if (ui->popup_ui.visible || ui->details_ui.visible) {
        ui->modal_rebuild_pending = true;
        return;
    }
    ui->modal_rebuild_pending = false;
    const lv_font_t *body = ui->font ? ui->font : LV_FONT_DEFAULT;
    const lv_font_t *mini = ui->mini ? ui->mini : body;
    epass_popup_menu_deinit(&ui->popup_ui);
    epass_details_deinit(&ui->details_ui);
    /* Keep popup card compact and readable in landscape (640x360) by passing a
     * portrait-proportioned basis sized to the shorter side. */
    int short_side = lw < lh ? lw : lh;
    int pop_w = short_side;
    int pop_h = short_side * 16 / 9;
    epass_popup_menu_init(&ui->popup_ui, pop_w, pop_h, body, mini);
    if (ui->popup_ui.card) {
        lv_obj_set_style_bg_opa(ui->popup_ui.card, LV_OPA_90, 0);
        lv_obj_set_style_max_height(ui->popup_ui.card, lh - 20, 0);
    }
    epass_details_init(&ui->details_ui, lw, lh, body, mini);
    if (ui->details_ui.root)
        lv_obj_set_style_bg_opa(ui->details_ui.root, LV_OPA_90, 0);
}

static void rebuild_playback_ui(vp_ui_t *ui, int lw, int lh)
{
    const lv_font_t *body = ui->font ? ui->font : LV_FONT_DEFAULT;
    const lv_font_t *mini = ui->mini ? ui->mini : body;
    bool land = (lw > lh);

    if (ui->playback_root) {
        lv_obj_delete(ui->playback_root);
        ui->playback_root = NULL;
    }

    lv_obj_t *screen = lv_screen_active();
    lv_obj_t *root = ui->playback_root = lv_obj_create(screen);
    lv_obj_remove_style_all(root);
    lv_obj_set_size(root, lw, lh);
    lv_obj_set_pos(root, 0, 0);
    lv_obj_set_style_bg_opa(root, LV_OPA_TRANSP, 0);
    lv_obj_remove_flag(root, LV_OBJ_FLAG_SCROLLABLE);

    /* Immersive 2 px bottom progress bar (matches ebook_reader). */
    ui->immersive_bar = lv_bar_create(root);
    lv_obj_set_pos(ui->immersive_bar, 0, lh - 2);
    lv_obj_set_size(ui->immersive_bar, lw, 2);
    lv_bar_set_range(ui->immersive_bar, 0, 1000);
    lv_obj_set_style_radius(ui->immersive_bar, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(ui->immersive_bar, 0, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(ui->immersive_bar, lv_color_hex(0x2c3440), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(ui->immersive_bar, LV_OPA_70, LV_PART_MAIN);
    lv_obj_set_style_bg_color(ui->immersive_bar, lv_color_hex(0x3584e4), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(ui->immersive_bar, LV_OPA_COVER, LV_PART_INDICATOR);

    /* Floating semi-transparent SRT subtitle pill above the 2 px strip. */
    ui->subtitle_box = lv_obj_create(root);
    lv_obj_remove_style_all(ui->subtitle_box);
    lv_obj_set_size(ui->subtitle_box, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_max_width(ui->subtitle_box, lw - 28, 0);
    lv_obj_set_style_bg_color(ui->subtitle_box, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(ui->subtitle_box, LV_OPA_60, 0);
    lv_obj_set_style_radius(ui->subtitle_box, 8, 0);
    lv_obj_set_style_pad_hor(ui->subtitle_box, 12, 0);
    lv_obj_set_style_pad_ver(ui->subtitle_box, 4, 0);
    lv_obj_remove_flag(ui->subtitle_box, LV_OBJ_FLAG_SCROLLABLE);
    ui->subtitle = lv_label_create(ui->subtitle_box);
    lv_obj_set_style_max_width(ui->subtitle, lw - 52, 0);
    lv_obj_set_style_text_font(ui->subtitle, body, 0);
    lv_obj_set_style_text_color(ui->subtitle, lv_color_white(), 0);
    lv_obj_set_style_text_align(ui->subtitle, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(ui->subtitle, LV_LABEL_LONG_WRAP);
    lv_label_set_text(ui->subtitle, ui->cue ? ui->cue : "");
    lv_obj_align(ui->subtitle_box, LV_ALIGN_BOTTOM_MID, 0, land ? -10 : -14);
    hide(ui->subtitle_box, true);

    /* Fullscreen transient seek strip (shown during long KEY_1/2 in immersive mode). */
    ui->quick = lv_obj_create(root);
    lv_obj_remove_style_all(ui->quick);
    lv_obj_set_size(ui->quick, lw, 30);
    lv_obj_set_pos(ui->quick, 0, lh - 30);
    lv_obj_set_style_bg_opa(ui->quick, LV_OPA_TRANSP, 0);
    lv_obj_remove_flag(ui->quick, LV_OBJ_FLAG_SCROLLABLE);
    ui->strip_lbl = lv_label_create(ui->quick);
    lv_obj_set_style_text_font(ui->strip_lbl, mini, 0);
    lv_obj_set_style_text_color(ui->strip_lbl, lv_color_white(), 0);
    lv_obj_set_style_bg_color(ui->strip_lbl, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(ui->strip_lbl, LV_OPA_70, 0);
    lv_obj_set_style_pad_hor(ui->strip_lbl, 8, 0);
    lv_obj_set_style_pad_ver(ui->strip_lbl, 2, 0);
    lv_obj_set_style_radius(ui->strip_lbl, 6, 0);
    lv_obj_align(ui->strip_lbl, LV_ALIGN_TOP_MID, 0, 0);
    lv_label_set_text(ui->strip_lbl, "00:00");
    ui->strip = lv_bar_create(ui->quick);
    lv_obj_set_pos(ui->strip, 0, 26);
    lv_obj_set_size(ui->strip, lw, 4);
    lv_bar_set_range(ui->strip, 0, 1000);
    lv_obj_set_style_radius(ui->strip, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(ui->strip, 0, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(ui->strip, lv_color_hex(0x2c3440), LV_PART_MAIN);
    lv_obj_set_style_bg_color(ui->strip, lv_color_hex(COLOR_ACCENT), LV_PART_INDICATOR);
    hide(ui->quick, true);

    /* Floating compact volume hint pill (short KEY_1/2 in immersive mode). */
    ui->volume_hint = lv_label_create(root);
    lv_obj_set_style_text_font(ui->volume_hint, mini, 0);
    lv_obj_set_style_text_color(ui->volume_hint, lv_color_white(), 0);
    lv_obj_set_style_bg_color(ui->volume_hint, lv_color_hex(0x161c24), 0);
    lv_obj_set_style_bg_opa(ui->volume_hint, LV_OPA_80, 0);
    lv_obj_set_style_radius(ui->volume_hint, 10, 0);
    lv_obj_set_style_pad_hor(ui->volume_hint, 12, 0);
    lv_obj_set_style_pad_ver(ui->volume_hint, 6, 0);
    lv_obj_set_pos(ui->volume_hint, 14, 14);
    lv_label_set_text(ui->volume_hint, "");
    hide(ui->volume_hint, true);

    /* E-book-style semi-transparent top bar (shown simultaneously with nav_root). */
    int top_h = land ? 46 : 56;
    ui->nav_top_root = lv_obj_create(root);
    lv_obj_remove_style_all(ui->nav_top_root);
    lv_obj_set_size(ui->nav_top_root, lw, top_h);
    lv_obj_set_pos(ui->nav_top_root, 0, 0);
    lv_obj_set_style_bg_color(ui->nav_top_root, lv_color_hex(EPASS_COL_HEADER), 0);
    lv_obj_set_style_bg_opa(ui->nav_top_root, LV_OPA_80, 0);
    lv_obj_remove_flag(ui->nav_top_root, LV_OBJ_FLAG_SCROLLABLE);

    int time_w = land ? 116 : 108;
    ui->nav_title = epass_caption(ui->nav_top_root, body, EPASS_COL_TEXT,
                                  14, land ? 4 : 8, lw - time_w - 34, 24, "");
    lv_label_set_long_mode(ui->nav_title, LV_LABEL_LONG_DOT);
    ui->nav_count = epass_caption(ui->nav_top_root, mini, EPASS_COL_SUBTEXT,
                                  lw - time_w - 14, land ? 7 : 10, time_w, 20, "");
    lv_obj_set_style_text_align(ui->nav_count, LV_TEXT_ALIGN_RIGHT, 0);
    ui->nav_meta = epass_caption(ui->nav_top_root, mini, EPASS_COL_SUBTEXT,
                                 14, land ? 26 : 32, lw - 28, 18, "");
    lv_label_set_long_mode(ui->nav_meta, LV_LABEL_LONG_DOT);
    hide(ui->nav_top_root, true);

    /* E-book-style semi-transparent bottom console with 5 flat buttons. */
    int nav_h = land ? 96 : 124;
    ui->nav_root = lv_obj_create(root);
    lv_obj_remove_style_all(ui->nav_root);
    lv_obj_set_size(ui->nav_root, lw, nav_h);
    lv_obj_set_pos(ui->nav_root, 0, lh - nav_h);
    lv_obj_set_style_bg_color(ui->nav_root, lv_color_hex(EPASS_COL_BG_LIST), 0);
    lv_obj_set_style_bg_opa(ui->nav_root, LV_OPA_80, 0);
    lv_obj_remove_flag(ui->nav_root, LV_OBJ_FLAG_SCROLLABLE);

    int bar_x = land ? 20 : 16;
    int bar_w = lw - 2 * bar_x;
    int bar_y = land ? 28 : 34;
    ui->nav_bar = lv_bar_create(ui->nav_root);
    lv_obj_set_pos(ui->nav_bar, bar_x, bar_y);
    lv_obj_set_size(ui->nav_bar, bar_w, 8);
    lv_bar_set_range(ui->nav_bar, 0, 1000);
    lv_obj_set_style_radius(ui->nav_bar, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(ui->nav_bar, 0, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(ui->nav_bar, lv_color_hex(0x34404b), LV_PART_MAIN);
    lv_obj_set_style_bg_color(ui->nav_bar, lv_color_hex(0x3584e4), LV_PART_INDICATOR);

    epass_timeline_init(&ui->nav_timeline, ui->nav_root, bar_x - 6, bar_y - 20,
                        bar_w + 12, 28, mini);
    ui->nav_cursor_page = epass_caption(ui->nav_root, mini, EPASS_COL_TEXT, 0,
                                        bar_y + 10, 62, 18, "");
    lv_obj_set_style_text_align(ui->nav_cursor_page, LV_TEXT_ALIGN_CENTER, 0);
    hide(ui->nav_cursor_page, true);

    int pad_x = land ? 20 : 14;
    int gap = land ? 10 : 6;
    int btn_w = (lw - 2 * pad_x - (VP_BTN_COUNT - 1) * gap) / VP_BTN_COUNT;
    int btn_h = land ? 32 : 34;
    int btn_y = nav_h - btn_h - (land ? 10 : 14);
    for (int i = 0; i < VP_BTN_COUNT; ++i) {
        lv_obj_t *b = ui->nav_btns[i] = lv_obj_create(ui->nav_root);
        lv_obj_remove_style_all(b);
        lv_obj_set_pos(b, pad_x + i * (btn_w + gap), btn_y);
        lv_obj_set_size(b, btn_w, btn_h);
        lv_obj_set_style_bg_color(b, lv_color_hex(EPASS_COL_BTN), 0);
        lv_obj_set_style_bg_opa(b, LV_OPA_90, 0);
        lv_obj_set_style_radius(b, 6, 0);
        lv_obj_remove_flag(b, LV_OBJ_FLAG_SCROLLABLE);
        ui->nav_btn_lbls[i] = epass_caption(b, mini, EPASS_COL_TEXT, 0,
                                            (btn_h - 18) / 2, btn_w, 20, "");
        lv_obj_set_style_text_align(ui->nav_btn_lbls[i], LV_TEXT_ALIGN_CENTER, 0);
    }
    hide(ui->nav_root, true);

    update_console_chrome(ui);
    update_progress(ui);
}

static void sync_playback_rotation(vp_ui_t *ui, bool force)
{
    if (!ui->playing)
        return;
    int ang = mediaplayer_get_rotation(ui->mp);
    if (!force && ang == ui->last_angle)
        return;
    ui->last_angle = ang;
    vp_platform_set_rotation(ui->platform, ang);
    int lw = vp_platform_logical_width(ui->platform);
    int lh = vp_platform_logical_height(ui->platform);
    rebuild_playback_ui(ui, lw, lh);
    rebuild_modal_overlays(ui, lw, lh);
    show_scene(ui);
}

static void seek_step(vp_ui_t *ui, int dir, uint32_t step, uint32_t now)
{
    uint32_t duration = mediaplayer_get_duration_ms(ui->mp);
    if (!duration)
        return;
    bool already_seeking = ui->seeking;
    uint32_t pos = already_seeking ? ui->target : mediaplayer_get_position_ms(ui->mp);
    int64_t target = (int64_t)pos + (int64_t)dir * step;
    ui->target = target < 0 ? 0 : target >= duration ? duration - 1 : (uint32_t)target;
    ui->seek_at = now;
    ui->seeking = true;
    update_progress(ui);
    if (!already_seeking)
        show_scene(ui);
}

static void commit_seek(vp_ui_t *ui)
{
    if (!ui->seeking)
        return;
    mediaplayer_seek_ms(ui->mp, ui->target);
    ui->seeking = false;
    show_scene(ui);
}

static void move_list(vp_ui_t *ui, int dir)
{
    size_t old = ui->selected;
    if (ui->settings) {
        int next = ((int)ui->option + dir) % OPT_COUNT;
        if (next < 0)
            next += OPT_COUNT;
        ui->option = (unsigned)next;
        refresh_settings(ui);
        return;
    }
    if (!ui->browse_model.files.count)
        return;
    if (dir < 0) {
        size_t step = (size_t)(-dir);
        ui->selected = old > step ? old - step : 0;
    } else if (dir > 0) {
        size_t step = (size_t)dir;
        ui->selected = old + step < ui->browse_model.files.count ? old + step : ui->browse_model.files.count - 1;
    }
    if (old != ui->selected)
        refresh_list(ui);
}

static void open_history_details(vp_ui_t *ui)
{
    if (ui->row >= ui->history.count)
        return;
    bool zh = ui->font != NULL;
    const vp_seen_t *r = &ui->history.rec[ui->row];
    char path[PATH_MAX], text[1024];
    snprintf(path, sizeof path, VIDEO_DIR "/%s", r->id.name);
    unsigned fps = r->frame_us ? 10000000u / r->frame_us : 0;
    snprintf(text, sizeof text,
             zh ? "文件名:  %s\n大小:  %lld KB (%.1f MB)\n时长:  %02u:%02u\n"
                  "分辨率:  %u x %u\n帧率:  %u.%u FPS\n路径:  %s"
                : "File:  %s\nSize:  %lld KB (%.1f MB)\nDuration:  %02u:%02u\n"
                  "Resolution:  %u x %u\nRate:  %u.%u FPS\nPath:  %s",
             r->id.name, r->id.bytes / 1024, (double)r->id.bytes / 1048576.0,
             r->duration / 60000, r->duration / 1000 % 60,
             r->width, r->height, fps / 10, fps % 10, path);
    epass_key_indicator_clear(&ui->indicator);
    epass_details_open(&ui->details_ui, zh ? "视频详情" : "Details", text);
    show_scene(ui);
}

static void open_history_menu(vp_ui_t *ui)
{
    if (ui->row >= ui->history.count)
        return;
    bool zh = ui->font != NULL;
    char shown[PATH_MAX];
    epass_browse_display_name(ui->history.rec[ui->row].id.name, shown, sizeof shown);
    const char *items_zh[] = {"播放", "视频详情", "删除此条记录", "清空全部历史", "返回"};
    const char *items_en[] = {"Play", "Details", "Delete entry", "Clear history", "Back"};
    epass_key_indicator_clear(&ui->indicator);
    epass_popup_menu_open(&ui->popup_ui, shown,
                          zh ? "最近播放" : "Recent",
                          zh ? items_zh : items_en, 5, 0,
                          (1 << 2) | (1 << 3), 3);
    show_scene(ui);
}

static void open_list_menu(vp_ui_t *ui)
{
    if (!ui->browse_model.files.count)
        return;
    bool zh = ui->font != NULL;
    bool is_dir = row_is_dir(ui, ui->selected);
    char shown[PATH_MAX];
    epass_browse_display_name(file_name(ui, ui->selected), shown, sizeof shown);
    const char *items_zh[] = {is_dir ? "打开" : "播放",
                              is_dir ? "文件夹详情" : "视频详情",
                              "返回"};
    const char *items_en[] = {is_dir ? "Open" : "Play",
                              is_dir ? "Folder details" : "Details",
                              "Back"};
    epass_key_indicator_clear(&ui->indicator);
    epass_popup_menu_open(&ui->popup_ui, shown,
                          option_value(OPT_END, ui->opts.value[OPT_END], zh),
                          zh ? items_zh : items_en, 3, 0, 0, 1);
    show_scene(ui);
}

static void open_play_menu(vp_ui_t *ui)
{
    bool zh = ui->font != NULL;
    bool is_paused = mediaplayer_get_paused(ui->mp);
    const char *items_zh[] = {is_paused ? "继续播放" : "暂停播放",
                              ui->subs_off ? "开启字幕" : "关闭字幕",
                              "旋转 +90°",
                              "返回"};
    const char *items_en[] = {is_paused ? "Resume" : "Pause",
                              ui->subs_off ? "Show subs" : "Hide subs",
                              "Rotate +90°",
                              "Back"};
    char sub[48];
    snprintf(sub, sizeof sub, zh ? "当前方向 %d° · 视频不暂停" : "%d deg · Playing",
             mediaplayer_get_rotation(ui->mp));
    epass_key_indicator_clear(&ui->indicator);
    epass_popup_menu_open(&ui->popup_ui, ui->current.name[0] ? ui->current.name : NULL,
                          sub, zh ? items_zh : items_en, 4, 0, 0, 2);
    show_scene(ui);
}

static void handle_popup_result(vp_ui_t *ui, epass_dialog_result_t res)
{
    if (res < EPASS_DIALOG_ITEM_BASE) {
        show_scene(ui);
        return;
    }
    int idx = (int)res - EPASS_DIALOG_ITEM_BASE;
    if (ui->popup_ui.tag == 1) {
        if (idx == 0)
            open_selected(ui, false);
        else if (idx == 1)
            open_subpage(ui, SHOW_INFO);
    } else if (ui->popup_ui.tag == 3) {
        if (idx == 0)
            sub_key(ui, VP_KEY_ENTER, 0);
        else if (idx == 1)
            open_history_details(ui);
        else if (idx == 2) {
            if (history_remove_at(&ui->history, ui->row)) {
                (void)history_save(&ui->history);
                if (ui->row >= ui->history.count)
                    ui->row = ui->history.count ? ui->history.count - 1u : 0;
                refresh_subpage(ui);
                show_scene(ui);
            }
        } else if (idx == 3) {
            bool zh = ui->font != NULL;
            const char *c_zh[] = {"确认清空", "取消"};
            const char *c_en[] = {"Clear all", "Cancel"};
            epass_popup_menu_open(&ui->popup_ui,
                                  zh ? "清空全部历史？" : "Clear all history?",
                                  zh ? "此操作无法撤销" : "Cannot be undone",
                                  zh ? c_zh : c_en, 2, 1, 1, 4);
            show_scene(ui);
            return;
        }
    } else if (ui->popup_ui.tag == 4) {
        if (idx == 0) {
            history_clear(&ui->history);
            (void)history_save(&ui->history);
            ui->row = 0;
            refresh_subpage(ui);
            show_scene(ui);
        }
    } else if (ui->popup_ui.tag == 2) {
        if (idx == 0) {
            commit_seek(ui);
            mediaplayer_set_paused(ui->mp, !mediaplayer_get_paused(ui->mp));
            update_progress(ui);
        } else if (idx == 1) {
            toggle_subs(ui);
            update_progress(ui);
        } else if (idx == 2) {
            int next_ang = (mediaplayer_get_rotation(ui->mp) + 90) % 360;
            (void)mediaplayer_set_rotation(ui->mp, next_ang);
        }
    }
    show_scene(ui);
}

static void long_back(vp_ui_t *ui)
{
    ui->back_down = false;
    ui->held = VP_KEY_NONE;
    if (ui->playing) {
        commit_seek(ui);
        ui->volume_at = 0;
    }
    epass_key_indicator_clear(&ui->indicator);
    epass_volume_overlay_show(&ui->volume_ui);
    show_scene(ui);
}

static void long_confirm(vp_ui_t *ui)
{
    ui->confirm_down = false;
    ui->held = VP_KEY_NONE;
    if (!ui->playing) {
        if (ui->subpage == SHOW_HISTORY && ui->history.count)
            open_history_menu(ui);
        else if (!ui->settings && !ui->subpage && ui->browse_model.files.count)
            open_list_menu(ui);
        return;
    }
    commit_seek(ui);
    ui->volume_at = 0;
    open_play_menu(ui);
}

static void activate_console_btn(vp_ui_t *ui)
{
    switch (ui->nav_btn) {
    case VP_BTN_PLAY:
        mediaplayer_set_paused(ui->mp, !mediaplayer_get_paused(ui->mp));
        update_console_chrome(ui);
        break;
    case VP_BTN_SEEK:
        ui->nav_state = VP_NAV_PROGRESS_EDIT;
        ui->target = mediaplayer_get_position_ms(ui->mp);
        ui->nav_cursor_dim = false;
        ui->nav_blink_at = lv_tick_get() + 450u;
        update_console_chrome(ui);
        break;
    case VP_BTN_SUBS:
        toggle_subs(ui);
        update_console_chrome(ui);
        break;
    case VP_BTN_ROT: {
        int next_ang = (mediaplayer_get_rotation(ui->mp) + 90) % 360;
        (void)mediaplayer_set_rotation(ui->mp, next_ang);
        update_console_chrome(ui);
        break;
    }
    case VP_BTN_INFO:
        open_playing_details(ui);
        break;
    default:
        break;
    }
}

static void back_short_action(vp_ui_t *ui)
{
    if (ui->at_home)
        ui->should_exit = true;
    else if (!ui->playing) {
        if (!ui->settings && !ui->subpage && ui->browse_model.browse_dir[0] && view_up(ui)) {
            lv_label_set_text_static(ui->status, "");
            refresh_list(ui);
            show_scene(ui);
        } else
            show_home(ui);
    } else if (ui->nav_state == VP_NAV_PROGRESS_EDIT) {
        ui->seeking = false;
        ui->nav_state = VP_NAV_CONSOLE;
        update_console_chrome(ui);
        show_scene(ui);
    } else if (ui->nav_state == VP_NAV_CONSOLE || ui->seeking) {
        ui->seeking = false;
        ui->nav_state = VP_NAV_HIDDEN;
        show_scene(ui);
    } else
        stop_playback(ui, false);
}

void vp_ui_handle_key_event(vp_ui_t *ui, const vp_key_event_t *ev)
{
    int dir = ev->key == VP_KEY_PREV ? -1 : ev->key == VP_KEY_NEXT ? 1 : 0;
    if (ev->key < VP_KEY_PREV || ev->key > VP_KEY_BACK)
        return;
    hal_input_event_t e = {.key = (hal_key_t)(ev->key - VP_KEY_PREV), .pressed = ev->pressed};
    if (epass_volume_overlay_handle_event(&ui->volume_ui, &e)) {
        if (!ui->volume_ui.visible)
            show_scene(ui);
        return;
    }
    if (ui->details_ui.visible) {
        if (ev->repeat)
            return;
        if (ui->font)
            epass_key_indicator_event(&ui->indicator, &e,
                                      dir ? (dir < 0 ? "向上滚动" : "向下滚动") : "返回",
                                      dir ? "加速滚动" : NULL, HOLD_MS);
        if (epass_details_handle_event(&ui->details_ui, &e) == EPASS_DIALOG_CANCEL)
            show_scene(ui);
        return;
    }
    if (ui->popup_ui.visible) {
        if (ev->repeat)
            return;
        if (ui->font)
            epass_key_indicator_event(&ui->indicator, &e,
                                      dir                       ? (dir < 0 ? "上一项" : "下一项")
                                      : ev->key == VP_KEY_ENTER ? "确认"
                                                                : "关闭菜单",
                                      NULL, HOLD_MS);
        epass_dialog_result_t r = epass_popup_menu_handle_event(&ui->popup_ui, &e);
        if (r >= EPASS_DIALOG_ITEM_BASE || r == EPASS_DIALOG_CANCEL)
            handle_popup_result(ui, r);
        return;
    }
    if (ui->at_home) {
        if (ev->repeat)
            return;
        if (ui->font)
            epass_key_indicator_event(&ui->indicator, &e,
                                      dir                       ? (dir < 0 ? "上一项" : "下一项")
                                      : ev->key == VP_KEY_ENTER ? "打开"
                                                                : "退出",
                                      ev->key == VP_KEY_BACK ? "调整音量" : NULL, HOLD_MS);
        if (ev->key == VP_KEY_BACK) {
            if (ev->pressed) {
                ui->back_down = true;
                ui->back_at = lv_tick_get();
            } else if (ui->back_down) {
                ui->back_down = false;
                if (lv_tick_get() - ui->back_at >= CONFIRM_HOLD_MS)
                    long_back(ui);
                else
                    back_short_action(ui);
            }
            return;
        }
        if (ev->pressed)
            home_key(ui, ev->key, dir);
        return;
    }
    if (ui->subpage) {
        if (ev->repeat) {
            if (dir && !ui->playing && ui->subpage == SHOW_HISTORY)
                sub_key(ui, ev->key, dir * EPASS_BROWSE_REPEAT_STEP);
            return;
        }
        if (ui->font) {
            bool info = (ui->subpage == SHOW_INFO);
            bool hist = (ui->subpage == SHOW_HISTORY);
            epass_key_indicator_event(&ui->indicator, &e,
                                      dir                       ? (info ? "返回" : (dir < 0 ? "上一项" : "下一项"))
                                      : ev->key == VP_KEY_ENTER ? (info ? "返回" : "播放")
                                                                : "返回",
                                      hist && dir               ? "连续选择"
                                      : hist && ev->key == VP_KEY_ENTER && ui->history.count ? "视频操作"
                                      : !info && ev->key == VP_KEY_BACK ? "调整音量"
                                                                        : NULL,
                                      dir ? HOLD_MS : CONFIRM_HOLD_MS);
        }
        if (ev->key == VP_KEY_ENTER && ui->subpage == SHOW_HISTORY) {
            if (ev->pressed) {
                ui->confirm_down = true;
                ui->confirm_at = lv_tick_get();
            } else if (ui->confirm_down) {
                ui->confirm_down = false;
                if (lv_tick_get() - ui->confirm_at >= CONFIRM_HOLD_MS)
                    long_confirm(ui);
                else
                    sub_key(ui, ev->key, 0);
            }
            return;
        }
        if (ev->key == VP_KEY_BACK && ui->subpage == SHOW_HISTORY) {
            if (ev->pressed) {
                ui->back_down = true;
                ui->back_at = lv_tick_get();
            } else if (ui->back_down) {
                ui->back_down = false;
                if (lv_tick_get() - ui->back_at >= CONFIRM_HOLD_MS)
                    long_back(ui);
                else
                    sub_key(ui, ev->key, 0);
            }
            return;
        }
        if (ev->pressed)
            sub_key(ui, ev->key, dir);
        return;
    }
    bool prompt = ui->asking || ui->editing;
    if (ev->repeat) {
        if (dir && !ui->playing && !prompt)
            move_list(ui, dir * EPASS_BROWSE_REPEAT_STEP);
        return;
    }
    if (!ui->playing && ui->font) {
        bool is_dir = !ui->settings && ui->browse_model.files.count &&
                      row_is_dir(ui, ui->selected);
        const char *action = dir                       ? (prompt    ? "切换"
                                                          : dir < 0 ? "上一项"
                                                                    : "下一项")
                             : ev->key == VP_KEY_ENTER ? (prompt         ? "确认"
                                                          : ui->settings ? "修改"
                                                          : is_dir       ? "打开"
                                                                         : "播放")
                             : prompt                  ? "取消"
                                                       : "返回";
        const char *hold = prompt                                     ? NULL
                           : dir                                      ? "连续选择"
                           : ev->key == VP_KEY_ENTER && !ui->settings ? "文件操作"
                           : ev->key == VP_KEY_BACK                   ? "调整音量"
                                                                      : NULL;
        epass_key_indicator_event(&ui->indicator, &e, action, hold,
                                  dir ? HOLD_MS : CONFIRM_HOLD_MS);
    }
    if (prompt) {
        epass_edit_result_t result = epass_editor_event(&ui->choice, &e, lv_tick_get());
        if (result == EPASS_EDIT_CHANGED) {
            if (ui->editing)
                refresh_choice(ui);
            else
                lv_label_set_text(ui->value, ui->choice.value
                                                 ? (ui->font ? "<  从头播放  >" : "<  Restart  >")
                                                 : (ui->font ? "<  继续播放  >" : "<  Resume  >"));
        }
        if (result == EPASS_EDIT_SAVE || result == EPASS_EDIT_CANCEL) {
            ui->asking = ui->editing = false;
            hide(ui->prompt, true);
            epass_key_indicator_clear(&ui->indicator);
            if (result == EPASS_EDIT_SAVE) {
                if (ui->settings)
                    save_option(ui);
                else
                    open_selected(ui, true);
            }
        }
        return;
    }
    if (ev->pressed && ev->key != VP_KEY_ENTER)
        ui->confirm_down = false;
    if (ev->pressed && ev->key != VP_KEY_BACK)
        ui->back_down = false;
    if (ev->key == VP_KEY_ENTER) {
        if (ev->pressed) {
            ui->held = VP_KEY_NONE;
            ui->confirm_at = lv_tick_get();
            ui->confirm_down = true;
            return;
        }
        if (!ui->confirm_down)
            return;
        ui->confirm_down = false;
        if (!ui->settings && lv_tick_get() - ui->confirm_at >= CONFIRM_HOLD_MS)
            long_confirm(ui);
        else if (ui->settings)
            edit_option(ui);
        else if (!ui->playing)
            open_selected(ui, false);
        else if (ui->nav_state == VP_NAV_PROGRESS_EDIT) {
            ui->seeking = false;
            ui->nav_state = VP_NAV_CONSOLE;
            update_console_chrome(ui);
            show_scene(ui);
        } else if (ui->nav_state == VP_NAV_CONSOLE) {
            activate_console_btn(ui);
        } else {
            /* Short KEY_3 in immersive mode opens dual floating bars WITHOUT pausing. */
            commit_seek(ui);
            ui->volume_at = 0;
            ui->nav_state = VP_NAV_CONSOLE;
            ui->nav_btn = VP_BTN_PLAY;
            update_console_chrome(ui);
            show_scene(ui);
        }
        return;
    }
    if (ev->key == VP_KEY_BACK) {
        if (ev->pressed) {
            ui->held = VP_KEY_NONE;
            ui->back_at = lv_tick_get();
            ui->back_down = true;
            return;
        }
        if (!ui->back_down)
            return;
        ui->back_down = false;
        if (lv_tick_get() - ui->back_at >= CONFIRM_HOLD_MS)
            long_back(ui);
        else
            back_short_action(ui);
        return;
    }
    if (ev->pressed) {
        uint32_t now = lv_tick_get();
        if (dir) {
            ui->held = ev->key;
            ui->down_at = now;
            ui->repeat_at = now + HOLD_MS;
            ui->held_long = false;
            if (!ui->playing)
                move_list(ui, dir);
            else if (ui->nav_state == VP_NAV_CONSOLE) {
                ui->nav_btn = (ui->nav_btn + VP_BTN_COUNT + dir) % VP_BTN_COUNT;
                update_console_chrome(ui);
            } else if (ui->nav_state == VP_NAV_PROGRESS_EDIT) {
                seek_step(ui, dir, steps_ms[ui->opts.value[OPT_STEP]], now);
            }
            return;
        }
        ui->held = VP_KEY_NONE;
        return;
    }

    if (!dir || ev->key != ui->held)
        return;
    ui->held = VP_KEY_NONE;
    if (!ui->playing)
        return;
    if (ui->nav_state == VP_NAV_CONSOLE)
        return;
    if (ui->nav_state == VP_NAV_PROGRESS_EDIT) {
        /* Commit target seek immediately on KEY_1 / KEY_2 release (matches ebook_reader). */
        commit_seek(ui);
        update_console_chrome(ui);
        return;
    }
    if (ui->held_long || lv_tick_get() - ui->down_at >= HOLD_MS) {
        if (!ui->held_long)
            seek_step(ui, dir, steps_ms[ui->opts.value[OPT_STEP]], lv_tick_get());
        commit_seek(ui);
    } else {
        int volume = (int)ui->volume + dir;
        set_volume(ui, volume < 0 ? 0 : volume > 100 ? 100 : (unsigned)volume);
        lv_label_set_text_fmt(ui->volume_hint, LV_SYMBOL_VOLUME_MAX " %u%%", ui->volume);
        ui->volume_at = lv_tick_get() + 900;
        show_scene(ui);
    }
}

/* The decoder has already presented frame zero and paused by the time EOF is raised. */
static void on_finished(vp_ui_t *ui)
{
    if (!ui->external)
        clear_position(ui);
    ui->held = VP_KEY_NONE;
    ui->confirm_down = ui->back_down = ui->seeking = false;
    ui->volume_at = 0;
    epass_volume_overlay_hide(&ui->volume_ui);
    epass_popup_menu_close(&ui->popup_ui);
    epass_details_close(&ui->details_ui);
    unsigned mode = ui->opts.value[OPT_END];
    if (ui->external || mode == END_PAUSE) {
        ui->nav_state = VP_NAV_CONSOLE;
        ui->nav_btn = VP_BTN_PLAY;
        update_progress(ui);
        show_scene(ui);
        return;
    }
    ui->nav_state = VP_NAV_HIDDEN;
    ui->menu = false;
    size_t playable = playable_count(ui);
    if (mode == END_REPEAT_ONE || (mode == END_REPEAT_ALL && playable <= 1)) {
        mediaplayer_set_paused(ui->mp, false);
        show_scene(ui);
        return;
    }
    /* Do not remember the rewind frame or ask for a bookmark on automatic advances. */
    ui->current = (vp_bookmark_t){0};
    size_t next = next_playable(ui, ui->selected, mode == END_REPEAT_ALL);
    if (mode == END_LIST || (mode == END_NEXT && next == SIZE_MAX)) {
        stop_playback(ui, false);
        return;
    }
    if (next == SIZE_MAX)
        next = ui->selected;
    char path[PATH_MAX];
    int n = snprintf(path, sizeof path, VIDEO_DIR "/%s", file_name(ui, next));
    if (n < 0 || n >= (int)sizeof path || !vp_identify(&ui->current, path)) {
        stop_playback(ui, true);
        return;
    }
    mediaplayer_stop(ui->mp);
    ui->selected = next;
    if (start_playback(ui, path))
        clear_position(ui);
}

void vp_ui_tick(vp_ui_t *ui)
{
    uint32_t now = lv_tick_get();
    epass_key_indicator_tick(&ui->indicator);
    if (ui->playing) {
        sync_playback_rotation(ui, false);
        mp_status_t status = mediaplayer_get_status(ui->mp);
        if (status == MP_STATUS_ERROR || status == MP_STATUS_STOPPED) {
            ui->held = VP_KEY_NONE;
            stop_playback(ui, true);
            return;
        }
    }
    if (ui->playing && mediaplayer_take_finished(ui->mp)) {
        on_finished(ui);
        return;
    }
    if (ui->confirm_down && !ui->settings && now - ui->confirm_at >= CONFIRM_HOLD_MS)
        long_confirm(ui);
    if (ui->back_down && now - ui->back_at >= CONFIRM_HOLD_MS)
        long_back(ui);
    if (ui->details_ui.visible) {
        epass_details_tick(&ui->details_ui);
        return;
    }
    if (ui->popup_ui.visible) {
        epass_popup_menu_tick(&ui->popup_ui);
        return;
    }
    if (ui->volume_ui.visible) {
        epass_volume_overlay_tick(&ui->volume_ui);
        return;
    }
    if (ui->held != VP_KEY_NONE && (int32_t)(now - ui->repeat_at) >= 0) {
        int dir = ui->held == VP_KEY_PREV ? -1 : 1;
        uint32_t elapsed = now - ui->down_at;
        ui->held_long = true;
        ui->repeat_at = now + REPEAT_MS;
        if (ui->playing) {
            if (ui->nav_state == VP_NAV_HIDDEN || ui->nav_state == VP_NAV_PROGRESS_EDIT) {
                ui->volume_at = 0;
                seek_step(ui, dir,
                          steps_ms[ui->opts.value[OPT_STEP]] * (elapsed >= 2200   ? 4
                                                                : elapsed >= 1100 ? 2
                                                                                  : 1),
                          now);
            } else if (ui->nav_state == VP_NAV_CONSOLE) {
                ui->nav_btn = (ui->nav_btn + VP_BTN_COUNT + dir) % VP_BTN_COUNT;
                update_console_chrome(ui);
            }
        } else if (ui->subpage == SHOW_HISTORY) {
            sub_key(ui, ui->held, dir);
        } else {
            move_list(ui, dir);
        }
    }
    if (ui->nav_state == VP_NAV_PROGRESS_EDIT && (int32_t)(now - ui->nav_blink_at) >= 0) {
        ui->nav_blink_at = now + 450u;
        ui->nav_cursor_dim = !ui->nav_cursor_dim;
        update_console_chrome(ui);
    }
    if (ui->volume_at && (int32_t)(now - ui->volume_at) >= 0) {
        ui->volume_at = 0;
        show_scene(ui);
    }
    if (ui->modal_rebuild_pending && !ui->popup_ui.visible && !ui->details_ui.visible)
        rebuild_modal_overlays(ui, vp_platform_logical_width(ui->platform),
                               vp_platform_logical_height(ui->platform));
    if (ui->playing && !ui->subs_off && ui->subtitles) {
        const char *cue = srt_at(ui->subtitles, mediaplayer_get_position_ms(ui->mp));
        if (cue != ui->cue) {
            ui->cue = cue;
            if (cue && ui->subtitle)
                lv_label_set_text(ui->subtitle, cue);
            show_scene(ui);
        }
    }
    if (ui->playing)
        update_progress(ui);
}

bool vp_ui_should_exit(vp_ui_t *ui) { return ui->should_exit; }

static lv_obj_t *panel(lv_obj_t *parent, int width, int height)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, width, height);
    lv_obj_set_style_bg_color(obj, lv_color_hex(COLOR_BG), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    return obj;
}

/* Match the recorder's 153 x 146 tiles without scaling a small font glyph. */
static void icon_box(lv_layer_t *layer, int x, int y, int w, int h, int r, int scale,
                     lv_color_t color)
{
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = color;
    d.bg_opa = LV_OPA_COVER;
    d.radius = r * scale;
    lv_area_t area = {x, y, x + w * scale - 1, y + h * scale - 1};
    lv_draw_rect(layer, &d, &area);
}

static void draw_home_icon(lv_event_t *event)
{
    lv_obj_t *tile = lv_event_get_target(event);
    lv_layer_t *layer = lv_event_get_layer(event);
    unsigned id = (uintptr_t)lv_event_get_user_data(event);
    lv_area_t area;
    lv_obj_get_coords(tile, &area);
    int k = LV_MAX(1, (lv_area_get_width(&area) + 76) / 153);
    int x = (area.x1 + area.x2) / 2, y = area.y1 + 54 * k;
    lv_color_t ink = lv_color_hex(0x9bc8ff);
    lv_color_t bg = lv_obj_get_style_bg_color(tile, LV_PART_MAIN);
    if (id == HOME_FILES) {
        icon_box(layer, x - 24 * k, y - 19 * k, 48, 38, 5, k, ink);
        icon_box(layer, x - 15 * k, y - 15 * k, 30, 30, 2, k, bg);
        for (int side = -1; side <= 1; side += 2)
            for (int j = -1; j <= 1; ++j)
                icon_box(layer, x + (side * 20 - 2) * k, y + (10 * j - 2) * k, 4, 5, 1, k, bg);
    } else if (id == HOME_LAST) {
        icon_box(layer, x - 23 * k, y - 23 * k, 46, 46, 23, k, ink);
        icon_box(layer, x - 20 * k, y - 20 * k, 40, 40, 20, k, bg);
    } else {
        for (int j = -1; j <= 1; ++j) {
            int cy = y + 15 * j * k;
            if (id == HOME_HISTORY) {
                icon_box(layer, x - 22 * k, cy - 3 * k, 7, 7, 3, k, ink);
                icon_box(layer, x - 9 * k, cy - 2 * k, 31, 5, 2, k, ink);
            } else {
                icon_box(layer, x - 22 * k, cy - 2 * k, 44, 4, 2, k, ink);
                icon_box(layer, x + (j ? -14 : 4) * k, cy - 5 * k, 10, 10, 5, k, ink);
            }
        }
        return;
    }
    lv_draw_triangle_dsc_t play;
    lv_draw_triangle_dsc_init(&play);
    play.color = ink;
    play.opa = LV_OPA_COVER;
    play.p[0] = (lv_point_precise_t){x - 6 * k, y - 10 * k};
    play.p[1] = (lv_point_precise_t){x + 11 * k, y};
    play.p[2] = (lv_point_precise_t){x - 6 * k, y + 10 * k};
    lv_draw_triangle(layer, &play);
}

vp_ui_t *vp_ui_create(vp_platform_t *platform, mediaplayer_t *mp, const char *path)
{
    vp_ui_t *ui = calloc(1, sizeof(*ui));
    if (!ui)
        return NULL;
    ui->platform = platform;
    ui->mp = mp;
    ui->external = path != NULL;
    char settings_file[512];
    if (vp_cfg_file("settings", settings_file, sizeof(settings_file), false))
        options_load(settings_file, &ui->opts);
    epass_volume_overlay_init(&ui->volume_ui, get_volume, set_volume, ui);
    epass_volume_overlay_place(&ui->volume_ui, 6);
    volume_load(ui);
    mediaplayer_set_volume(mp, ui->volume);
    int width = platform->width, height = platform->height;
    lv_obj_t *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, lv_color_hex(COLOR_BG), 0);
    lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    {
        char font_path[512];
        if (epass_font_resolve(EPASS_FONT_BODY, NULL, font_path, sizeof(font_path))) {
            ui->font = lv_freetype_font_create(font_path, LV_FREETYPE_FONT_RENDER_MODE_BITMAP,
                                               18 * height / 640, LV_FREETYPE_FONT_STYLE_NORMAL);
            if (ui->font)
                ui->mini = lv_freetype_font_create(font_path, LV_FREETYPE_FONT_RENDER_MODE_BITMAP,
                                                   14 * height / 640, LV_FREETYPE_FONT_STYLE_NORMAL);
        }
    }
    const lv_font_t *body = ui->font ? ui->font : LV_FONT_DEFAULT;
    const lv_font_t *mini = ui->mini ? ui->mini : body;
    ui->home = panel(screen, width, height);
    epass_caption(ui->home, body, 0xffffff, width / 20, height / 40, width * 9 / 10, height / 16,
                  ui->font ? "视频播放器" : "Videos");
    const char *const names[][2] = {{"Videos", "视频列表"},
                                    {"Recent", "最近播放"},
                                    {"Last video", "上次播放"},
                                    {"Settings", "设置"}};
    int w = width * 153 / 360, h = height * 146 / 640;
    for (unsigned i = 0; i < HOME_COUNT; ++i) {
        lv_obj_t *tile = ui->tiles[i] = panel(ui->home, w, h);
        lv_obj_set_pos(tile, width * (20 + 167 * (i % 2)) / 360,
                       height * (92 + 160 * (i / 2)) / 640);
        lv_obj_set_style_radius(tile, 12, 0);
        lv_obj_set_style_border_color(tile, lv_color_hex(0x9bc8ff), 0);
        lv_obj_add_event_cb(tile, draw_home_icon, LV_EVENT_DRAW_MAIN, (void *)(uintptr_t)i);
        lv_obj_t *title =
            epass_caption(tile, body, 0xffffff, 0, 0, w - 8, h / 4, names[i][ui->font != NULL]);
        lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(title, LV_ALIGN_TOP_MID, 0, h * 109 / 146);
    }
    ui->home_status = epass_caption(ui->home, mini, 0xb6beca, width / 20, height * 9 / 10,
                                    width * 9 / 10, height / 16, "");
    hide(ui->home, true);
    epass_picker_init(&ui->picker, screen, width, height, ui->font ? "视频播放器" : "Videos", body,
                      mini);
    epass_browse_view_attach(&ui->browse, &ui->picker);
    ui->list = ui->picker.root;
    ui->status = ui->picker.status;
    for (int i = 0; i < OPT_COUNT; i++) {
        ui->option_values[i] =
            epass_caption(ui->picker.row[i], body, 0x9bc8ff, width * 155 / 360, height * 4 / 640,
                          width * 169 / 360, height * 29 / 640, "");
        lv_obj_set_style_text_align(ui->option_values[i], LV_TEXT_ALIGN_RIGHT, 0);
        hide(ui->option_values[i], true);
    }
    epass_choice_dialog_init(
        width, height, body, mini, &ui->prompt, &ui->title, &ui->value, &ui->desc,
        ui->font ? "1 / 2  切换    3  确认    4  取消" : "1 / 2  Select    3  OK    4  Back");
    epass_key_indicator_init(&ui->indicator, body, mini);
    ui->last_angle = -1;
    rebuild_modal_overlays(ui, width, height);
    rebuild_playback_ui(ui, width, height);
    hide(ui->playback_root, true);

    if (!path) {
        epass_browse_model_init(&ui->browse_model);
        epass_catalog_scan_options_t scan = {.accept = accept_video};
        char index_file[512];
        bool have_index = vp_cfg_file("index", index_file, sizeof(index_file), false);
        bool cached = have_index && epass_catalog_load(&ui->browse_model.catalog, VIDEO_DIR, index_file);
        bool scanned = epass_catalog_scan(&ui->browse_model.catalog, VIDEO_DIR, &scan);
        if (scanned && vp_cfg_file("index", index_file, sizeof(index_file), true))
            (void)epass_catalog_save(&ui->browse_model.catalog, index_file);
        ui->scan_failed = !scanned && !cached;
        if (ui->scan_failed)
            lv_label_set_text(ui->status,
                              ui->font ? "无法读取 /sd/video" : "Cannot read /sd/video");
        else if (!view_enter(ui, "") || !ui->browse_model.files.count)
            lv_label_set_text(ui->status, ui->font ? "暂无视频" : "No videos");
        else if (ui->opts.value[OPT_RESUME] != RESUME_NEVER) {
            char last_file[512];
            if (vp_cfg_file("last", last_file, sizeof(last_file), false) &&
                vp_bookmark_read(last_file, &ui->saved)) {
            char last[PATH_MAX], dir[PATH_MAX];
            snprintf(last, sizeof last, VIDEO_DIR "/%s", ui->saved.name);
            snprintf(dir, sizeof dir, "%s", ui->saved.name);
            char *slash = strrchr(dir, '/');
            if (slash)
                *slash = 0;
            else
                dir[0] = 0;
            if (vp_identify(&ui->current, last) && vp_same_file(&ui->current, &ui->saved) &&
                view_enter(ui, dir)) {
                for (size_t i = 0; i < ui->browse_model.files.count; ++i) {
                    if (!row_is_dir(ui, i) && !strcmp(ui->saved.name, file_name(ui, i))) {
                        ui->selected = i;
                        break;
                    }
                }
            } else {
                ui->saved = (vp_bookmark_t){0};
            }
            }
        }
    }
    if (ui->browse_model.files.count)
        history_load(&ui->history);
    if (ui->browse_model.files.count)
        lv_label_set_text_static(ui->status, "");
    refresh_list(ui);
    if (path)
        start_playback(ui, path);
    else
        show_home(ui);
    ui->fade_ready = true;
    return ui;
}

void vp_ui_destroy(vp_ui_t *ui)
{
    if (!ui)
        return;
    if (ui->playing && mediaplayer_get_status(ui->mp) != MP_STATUS_ERROR)
        remember(ui);
    volume_save(ui);
    history_save(&ui->history);
    epass_volume_overlay_deinit(&ui->volume_ui);
    epass_popup_menu_deinit(&ui->popup_ui);
    epass_details_deinit(&ui->details_ui);
    epass_key_indicator_deinit(&ui->indicator);
    lv_obj_delete(ui->prompt);
    lv_obj_clean(lv_screen_active());
    if (ui->mini)
        lv_freetype_font_delete(ui->mini);
    if (ui->font)
        lv_freetype_font_delete(ui->font);
    epass_browse_model_clear(&ui->browse_model);
    free(ui->subtitles);
    free(ui);
}
