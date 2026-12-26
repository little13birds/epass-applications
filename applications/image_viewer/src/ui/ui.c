#include "ui.h"

#include "../viewer/iv_decode.h"
#include "../viewer/iv_gesture.h"
#include "../viewer/iv_view.h"
#include "attitude.h"
#include "epass_browse_tags.h"
#include "epass_browse_view.h"
#include "epass_dialogs.h"
#include "epass_imu_cursor.h"
#include "epass_imu_cursor_lvgl.h"
#include "epass_key_indicator.h"
#include "epass_picker.h"
#include "epass_theme.h"
#include "imu_cal.h"
#include "sensor.h"

/* lv_image_cache_drop is not exported in lvgl.h directly. */
#include <src/misc/cache/instance/lv_image_cache.h>

#include <dirent.h>
#include <limits.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "epass_font.h"

#ifndef FONT_REGISTRY_DIR
#define FONT_REGISTRY_DIR "/usr/share/fonts/epass"
#endif

typedef enum {
    IV_MODE_BROWSER = 0,
    IV_MODE_VIEW,
    IV_MODE_CURSOR,
} iv_mode_t;

enum {
    MENU_VIEW_TAG = 1,
    MENU_BROWSER_TAG = 2,
};

enum {
    ACT_NONE = 0,
    VACT_CURSOR,
    VACT_FIT,
    VACT_1TO1,
    VACT_ROTATE,
    VACT_STATUS,
    VACT_DETAILS,
    VACT_GIF_TOGGLE,
    VACT_GIF_RESTART,
    BACT_OPEN,
    BACT_DETAILS,
    BACT_REFRESH,
    BACT_ROOT_SD,
};

typedef struct {
    iv_img_info_t info;
    iv_decoded_t decoded;
    char error[96];
    bool probed;
} iv_load_result_t;

struct iv_ui {
    iv_platform_t *platform;
    iv_gallery_t *gallery;
    char root_dir[PATH_MAX];
    bool external_open;

    iv_mode_t mode;
    size_t browse_sel;
    bool status_visible;
    bool should_exit;
    bool fade_ready;
    bool current_is_gif;
    bool gif_paused;
    bool has_header;
    bool using_decoded;
    lv_image_header_t header;
    iv_decoded_t decoded;
    lv_image_dsc_t img_dsc;
    iv_img_info_t img_info;

    lv_font_t *body_font, *small_font;
    const lv_font_t *body, *small;

    epass_picker_t picker;
    epass_popup_menu_t popup;
    epass_details_t details;
    epass_key_indicator_t indicator;

    lv_obj_t *view_root;
    lv_obj_t *image;
    lv_obj_t *error_label;
    lv_obj_t *placeholder;
    bool loading, placeholder_painted;
    pthread_t loader;
    pthread_mutex_t load_mu;
    pthread_cond_t load_cv;
    bool load_stop, load_queued, load_ready;
    unsigned load_generation;
    char load_path[PATH_MAX];
    iv_load_result_t load_result;
    lv_obj_t *status;

    /* Cursor mode overlays: fixed anchor coordinate lines + origin->cursor line + box zoom + hint. */
    lv_obj_t *anchor_h, *anchor_v, *anchor_dot;
    lv_obj_t *drag_line;
    lv_point_precise_t drag_pts[2];
    lv_obj_t *zoom_box;
    lv_obj_t *gesture_hint;
    /* Lightweight Mini-map wireframe shown when zoom > 1.25x. */
    lv_obj_t *minimap, *minimap_rect;
    int menu_actions[8];
    uint32_t status_notice_until;

    iv_view_t view;
    iv_gesture_t gesture;
    imu_sensor_t sensor;
    attitude_t attitude;
    epass_imu_cal_t cal;
    bool imu_online, cal_dirty;
    uint32_t next_imu_probe, prev_sample_ms;

    epass_imu_cursor_t cursor;
    epass_imu_cursor_lvgl_t cursor_ov;

    bool enter_down, enter_long_fired;
    uint32_t enter_down_at;
    bool key3_tap_only;
    /* Dirty-check & throttle caches to avoid redundant renders during drag. */
    int last_lv_scale, last_rot_deg, last_pos_x, last_pos_y, last_buf_w, last_buf_h;
    bool transform_valid;
    int shown_hint_action;
    uint32_t last_pan_commit_ms;
    char lvgl_src[PATH_MAX + 4];
};

static int sx(const iv_ui_t *ui, int n) { return epass_sx(ui->platform->width, n); }
static int sy(const iv_ui_t *ui, int n) { return epass_sy(ui->platform->height, n); }

static void hide(lv_obj_t *obj, bool hidden)
{
    if (!obj) return;
    if (hidden) lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
}

static lv_font_t *load_font(int font_px)
{
    char path[512];
    if (!epass_font_resolve(EPASS_FONT_BODY, NULL, path, sizeof(path)))
        return NULL;
    return lv_freetype_font_create(path, LV_FREETYPE_FONT_RENDER_MODE_BITMAP,
                                   (uint32_t)(font_px > 6 ? font_px : 6),
                                   LV_FREETYPE_FONT_STYLE_NORMAL);
}

static const char *basename_of(const char *path)
{
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

static const char *browser_name(void *ctx, size_t i)
{
    iv_ui_t *ui = ctx;
    if (i >= ui->gallery->count) return "";
    return basename_of(ui->gallery->paths[i]);
}

static epass_browse_tag_t browser_tag(void *ctx, size_t i)
{
    iv_ui_t *ui = ctx;
    if (i < ui->gallery->count && ui->gallery->is_dir && ui->gallery->is_dir[i])
        return EPASS_BROWSE_TAG_DIRECTORY;
    return EPASS_BROWSE_TAG_NONE;
}

static size_t count_dir_entries(const char *dir_path)
{
    DIR *d = opendir(dir_path);
    if (!d) return 0;
    size_t n = 0;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (e->d_name[0] != '.') n++;
    }
    closedir(d);
    return n;
}

static void refresh_browser(iv_ui_t *ui)
{
    if (ui->browse_sel >= ui->gallery->count)
        ui->browse_sel = ui->gallery->count ? ui->gallery->count - 1 : 0;
    epass_picker_refresh_tagged(&ui->picker, ui->gallery->count, ui->browse_sel,
                                browser_name, browser_tag, ui);
    char sub[PATH_MAX + 64];
    if (ui->gallery->count) {
        const char *p = ui->gallery->paths[ui->browse_sel];
        if (ui->gallery->is_dir && ui->gallery->is_dir[ui->browse_sel]) {
            snprintf(sub, sizeof(sub), "文件夹 · %zu 项 · %s",
                     count_dir_entries(p), ui->gallery->dir);
        } else {
            iv_img_info_t info;
            if (iv_probe_image(p, &info)) {
                snprintf(sub, sizeof(sub), "%s · %dx%d · %.1f KB",
                         iv_format_name(info.format), info.oriented_w, info.oriented_h,
                         (double)info.file_size / 1024.0);
            } else {
                struct stat st;
                if (stat(p, &st) == 0)
                    snprintf(sub, sizeof(sub), "%.1f KB · %s",
                             (double)st.st_size / 1024.0, ui->gallery->dir);
                else
                    snprintf(sub, sizeof(sub), "%s", ui->gallery->dir);
            }
        }
        lv_label_set_text(ui->picker.status, "");
    } else {
        snprintf(sub, sizeof(sub), "目录为空: %s", ui->gallery->dir[0] ? ui->gallery->dir : "/sd");
        lv_label_set_text(ui->picker.status, "放入 JPG/PNG/BMP/GIF，长按 3 刷新或切到 /sd");
    }
    epass_picker_set_info(&ui->picker,
                          ui->gallery->count ? basename_of(ui->gallery->paths[ui->browse_sel]) : "暂无图片",
                          sub, NULL);
}

static void show_status_notice(iv_ui_t *ui, const char *msg, uint32_t ms)
{
    lv_label_set_text(ui->status, msg);
    hide(ui->status, false);
    ui->status_notice_until = lv_tick_get() + ms;
    lv_obj_move_foreground(ui->status);
}

static void update_status(iv_ui_t *ui)
{
    if (ui->status_notice_until && (int32_t)(lv_tick_get() - ui->status_notice_until) < 0)
        return;
    ui->status_notice_until = 0;
    const char *path = iv_gallery_current(ui->gallery);
    char text[PATH_MAX + 128];
    const char *tag = ui->mode != IV_MODE_CURSOR ? ""
                    : ui->imu_online ? "[光标] "
                                     : "[等待 IMU] ";
    if (ui->current_is_gif) {
        int32_t frames = ui->image ? lv_gif_get_frame_count(ui->image) : 0;
        const char *state = ui->gif_paused ? "GIF 已暂停" : "GIF 播放中";
        if (frames > 1)
            snprintf(text, sizeof(text), "[%s · %d帧] %s  %zu/%zu  %dx%d",
                     state, (int)frames, basename_of(path),
                     ui->gallery->current + 1, ui->gallery->count,
                     ui->img_info.width, ui->img_info.height);
        else
            snprintf(text, sizeof(text), "[%s] %s  %zu/%zu  %dx%d",
                     state, basename_of(path),
                     ui->gallery->current + 1, ui->gallery->count,
                     ui->img_info.width, ui->img_info.height);
        lv_label_set_text(ui->status, text);
        return;
    }
    if (ui->has_header) {
        /* Real pixel scale relative to displayed buffer: 100% always means 1:1 pixels. */
        int pct = (int)lroundf(iv_view_buffer_scale(&ui->view) * 100.0f);
        const char *ds = (ui->using_decoded && ui->decoded.downsampled) ? " 降采样" : "";
        if (ui->view.rot_deg)
            snprintf(text, sizeof(text), "%s%s  %zu/%zu  %ux%u  %d%%%s  %d°",
                     tag, basename_of(path), ui->gallery->current + 1, ui->gallery->count,
                     (unsigned)ui->header.w, (unsigned)ui->header.h, pct, ds, ui->view.rot_deg);
        else
            snprintf(text, sizeof(text), "%s%s  %zu/%zu  %ux%u  %d%%%s",
                     tag, basename_of(path), ui->gallery->current + 1, ui->gallery->count,
                     (unsigned)ui->header.w, (unsigned)ui->header.h, pct, ds);
    } else {
        snprintf(text, sizeof(text), "%s%s  %zu/%zu",
                 tag, basename_of(path), ui->gallery->current + 1, ui->gallery->count);
    }
    lv_label_set_text(ui->status, text);
}

static void update_minimap(iv_ui_t *ui)
{
    if (!ui->minimap || !ui->minimap_rect)
        return;
    if (!ui->status_visible || ui->mode == IV_MODE_BROWSER || ui->current_is_gif ||
        !ui->has_header || !iv_view_can_pan(&ui->view) || ui->view.zoom <= 1.05f) {
        hide(ui->minimap, true);
        return;
    }
    int ix = 0, iy = 0, iw = 0, ih = 0;
    iv_view_screen_rect(&ui->view, &ix, &iy, &iw, &ih);
    if (iw <= 0 || ih <= 0) {
        hide(ui->minimap, true);
        return;
    }
    const int mw = sx(ui, 44);
    const int mh = sy(ui, 64);
    int fw = mw, fh = mh;
    if ((int64_t)iw * mh >= (int64_t)ih * mw) {
        fh = (int)((int64_t)ih * mw / iw);
        if (fh < 8) fh = 8;
    } else {
        fw = (int)((int64_t)iw * mh / ih);
        if (fw < 8) fw = 8;
    }
    lv_obj_set_size(ui->minimap, fw, fh);
    lv_obj_set_pos(ui->minimap, ui->platform->width - fw - sx(ui, 10), sy(ui, 10));

    int vx0 = (int)((int64_t)(-ix) * fw / iw);
    int vy0 = (int)((int64_t)(-iy) * fh / ih);
    int vw = (int)((int64_t)ui->platform->width * fw / iw);
    int vh = (int)((int64_t)ui->platform->height * fh / ih);
    if (vx0 < 0) vx0 = 0;
    if (vy0 < 0) vy0 = 0;
    if (vw > fw - vx0) vw = fw - vx0;
    if (vh > fh - vy0) vh = fh - vy0;
    if (vw < 4) vw = 4;
    if (vh < 4) vh = 4;
    lv_obj_set_pos(ui->minimap_rect, vx0, vy0);
    lv_obj_set_size(ui->minimap_rect, vw, vh);
    hide(ui->minimap, false);
    lv_obj_move_foreground(ui->minimap);
}

static void apply_view_transform(iv_ui_t *ui)
{
    if (!ui->image || ui->current_is_gif || !ui->has_header)
        return;
    int buf_w = ui->using_decoded ? ui->decoded.width : (int)ui->header.w;
    int buf_h = ui->using_decoded ? ui->decoded.height : (int)ui->header.h;
    int orig_w = ui->using_decoded ? ui->decoded.orig_w : (int)ui->header.w;
    if (buf_w <= 0 || buf_h <= 0 || orig_w <= 0)
        return;

    /* LVGL scale factor: 256 = 1.0x of the backing buffer. */
    float s = iv_view_buffer_scale(&ui->view);
    int lv_scale = (int)lroundf(s * 256.0f);
    if (lv_scale < 8) lv_scale = 8;
    if (lv_scale > 8192) lv_scale = 8192;
    int px = (ui->platform->width - buf_w) / 2 + (int)lroundf(ui->view.pan_x);
    int py = (ui->platform->height - buf_h) / 2 + (int)lroundf(ui->view.pan_y);

    bool geom_changed = !ui->transform_valid ||
                        lv_scale != ui->last_lv_scale ||
                        ui->view.rot_deg != ui->last_rot_deg ||
                        buf_w != ui->last_buf_w ||
                        buf_h != ui->last_buf_h;
    bool pos_changed = !ui->transform_valid || px != ui->last_pos_x || py != ui->last_pos_y;
    if (!geom_changed && !pos_changed)
        return;

    if (geom_changed) {
        lv_image_set_inner_align(ui->image, LV_IMAGE_ALIGN_CENTER);
        lv_image_set_pivot(ui->image, buf_w / 2, buf_h / 2);
        lv_image_set_scale(ui->image, (uint32_t)lv_scale);
        lv_image_set_rotation(ui->image, (int32_t)ui->view.rot_deg * 10);
        lv_obj_set_size(ui->image, buf_w, buf_h);
        ui->last_lv_scale = lv_scale;
        ui->last_rot_deg = ui->view.rot_deg;
        ui->last_buf_w = buf_w;
        ui->last_buf_h = buf_h;
        update_status(ui);
    }
    if (pos_changed) {
        lv_obj_set_pos(ui->image, px, py);
        ui->last_pos_x = px;
        ui->last_pos_y = py;
    }
    ui->transform_valid = true;
    update_minimap(ui);
}

static void hide_gesture_overlays(iv_ui_t *ui)
{
    hide(ui->anchor_h, true);
    hide(ui->anchor_v, true);
    hide(ui->anchor_dot, true);
    hide(ui->drag_line, true);
    hide(ui->zoom_box, true);
    hide(ui->gesture_hint, true);
    ui->shown_hint_action = -1;
}

static void place_gesture_anchor(iv_ui_t *ui)
{
    int ax = ui->gesture.anchor_x;
    int ay = ui->gesture.anchor_y;
    lv_obj_set_pos(ui->anchor_h, 0, ay);
    lv_obj_set_size(ui->anchor_h, ui->platform->width, 1);
    lv_obj_set_pos(ui->anchor_v, ax, 0);
    lv_obj_set_size(ui->anchor_v, 1, ui->platform->height);
    lv_obj_set_pos(ui->anchor_dot, ax - 3, ay - 3);
    ui->drag_pts[0] = (lv_point_precise_t){ (lv_value_precise_t)ax, (lv_value_precise_t)ay };
    ui->drag_pts[1] = (lv_point_precise_t){ (lv_value_precise_t)ax, (lv_value_precise_t)ay };
    lv_line_set_points(ui->drag_line, ui->drag_pts, 2);
    hide(ui->anchor_h, false);
    hide(ui->anchor_v, false);
    hide(ui->anchor_dot, false);
    hide(ui->drag_line, false);
}

static void sync_gesture_overlays(iv_ui_t *ui)
{
    if (ui->mode != IV_MODE_CURSOR || ui->gesture.drag == IV_DRAG_NONE) {
        hide_gesture_overlays(ui);
        return;
    }
    ui->drag_pts[0] = (lv_point_precise_t){
        (lv_value_precise_t)ui->gesture.anchor_x,
        (lv_value_precise_t)ui->gesture.anchor_y
    };
    ui->drag_pts[1] = (lv_point_precise_t){
        (lv_value_precise_t)ui->gesture.cur_x,
        (lv_value_precise_t)ui->gesture.cur_y
    };
    lv_line_set_points(ui->drag_line, ui->drag_pts, 2);
    hide(ui->drag_line, false);
    if (iv_gesture_show_box(&ui->gesture)) {
        int x0 = ui->gesture.anchor_x < ui->gesture.cur_x ? ui->gesture.anchor_x : ui->gesture.cur_x;
        int y0 = ui->gesture.anchor_y < ui->gesture.cur_y ? ui->gesture.anchor_y : ui->gesture.cur_y;
        int w = abs(ui->gesture.cur_x - ui->gesture.anchor_x);
        int h = abs(ui->gesture.cur_y - ui->gesture.anchor_y);
        lv_obj_set_pos(ui->zoom_box, x0, y0);
        lv_obj_set_size(ui->zoom_box, w > 1 ? w : 1, h > 1 ? h : 1);
        hide(ui->zoom_box, false);
    } else {
        hide(ui->zoom_box, true);
    }

    iv_gesture_action_t act = iv_gesture_preview(&ui->gesture);
    if ((int)act != ui->shown_hint_action) {
        ui->shown_hint_action = (int)act;
        lv_label_set_text(ui->gesture_hint, iv_gesture_action_label(act, ui->body_font != NULL));
    }
    int hx = ui->cursor.x + 12;
    int hy = ui->cursor.y - 26;
    if (hx + 96 > ui->platform->width) hx = ui->cursor.x - 102;
    if (hy < 4) hy = ui->cursor.y + 12;
    lv_obj_set_pos(ui->gesture_hint, hx, hy);
    hide(ui->gesture_hint, false);
}

/* The worker owns only its path snapshot and RGB565 buffer. LVGL objects,
 * the gallery and the displayed image remain exclusive to the UI thread. */
static void *image_loader(void *arg)
{
    iv_ui_t *ui = arg;
    pthread_mutex_lock(&ui->load_mu);
    for (;;) {
        while (!ui->load_stop && !ui->load_queued)
            pthread_cond_wait(&ui->load_cv, &ui->load_mu);
        if (ui->load_stop)
            break;
        unsigned generation = ui->load_generation;
        char path[PATH_MAX];
        memcpy(path, ui->load_path, sizeof path);
        ui->load_queued = false;
        pthread_mutex_unlock(&ui->load_mu);

        iv_load_result_t result = {0};
        result.probed = iv_probe_image(path, &result.info);
        if (result.probed && result.info.format != IV_FMT_GIF)
            iv_decode_probed_rgb565(path, &result.info, IV_PREVIEW_MAX_DIM,
                                    &result.decoded, result.error, sizeof result.error);

        pthread_mutex_lock(&ui->load_mu);
        if (ui->load_stop || generation != ui->load_generation) {
            iv_decoded_free(&result.decoded);
        } else {
            ui->load_result = result;
            ui->load_ready = true;
        }
    }
    pthread_mutex_unlock(&ui->load_mu);
    return NULL;
}

static void cancel_image_load(iv_ui_t *ui)
{
    pthread_mutex_lock(&ui->load_mu);
    ++ui->load_generation;
    ui->load_queued = ui->load_ready = false;
    iv_decoded_free(&ui->load_result.decoded);
    pthread_mutex_unlock(&ui->load_mu);
    ui->loading = false;
    hide(ui->placeholder, true);
}

static void placeholder_drawn(lv_event_t *event)
{
    iv_ui_t *ui = lv_event_get_user_data(event);
    ui->placeholder_painted = true;
}

static void show_current(iv_ui_t *ui)
{
    const char *path = iv_gallery_current(ui->gallery);
    cancel_image_load(ui);
    if (ui->mode == IV_MODE_CURSOR) {
        ui->mode = IV_MODE_VIEW;
        epass_imu_cursor_set_enabled(&ui->cursor, false);
        epass_imu_cursor_lvgl_sync(&ui->cursor_ov, &ui->cursor);
    }
    bool was_decoded = ui->using_decoded;
    ui->current_is_gif = false;
    ui->gif_paused = false;
    ui->has_header = false;
    ui->using_decoded = false;
    ui->transform_valid = false;
    ui->enter_down = false;
    ui->enter_long_fired = false;
    ui->key3_tap_only = false;
    iv_gesture_cancel(&ui->gesture);
    hide_gesture_overlays(ui);
    hide(ui->minimap, true);

    if (ui->image) {
        if (was_decoded)
            lv_image_cache_drop(&ui->img_dsc);
        else
            lv_image_cache_drop(ui->lvgl_src);
        lv_obj_delete(ui->image);
        ui->image = NULL;
    }
    iv_decoded_free(&ui->decoded);
    if (ui->error_label) {
        lv_obj_delete(ui->error_label);
        ui->error_label = NULL;
    }
    snprintf(ui->lvgl_src, sizeof(ui->lvgl_src), "A:%s", path);
    ui->status_notice_until = 0;
    hide(ui->status, true);
    ui->placeholder_painted = false;
    ui->loading = true;
    hide(ui->placeholder, false);
    lv_obj_move_foreground(ui->placeholder);

    pthread_mutex_lock(&ui->load_mu);
    snprintf(ui->load_path, sizeof ui->load_path, "%s", path);
    ui->load_queued = true;
    pthread_cond_signal(&ui->load_cv);
    pthread_mutex_unlock(&ui->load_mu);
}

static void poll_image_load(iv_ui_t *ui)
{
    /* Even a cached file must allow the placeholder to reach the display
     * before the UI starts a GIF or installs the finished bitmap. */
    if (!ui->placeholder_painted)
        return;
    pthread_mutex_lock(&ui->load_mu);
    if (!ui->load_ready) {
        pthread_mutex_unlock(&ui->load_mu);
        return;
    }
    iv_load_result_t result = ui->load_result;
    ui->load_result = (iv_load_result_t){0};
    ui->load_ready = false;
    pthread_mutex_unlock(&ui->load_mu);

    ui->loading = false;
    hide(ui->placeholder, true);
    hide(ui->status, !ui->status_visible);
    const char *path = iv_gallery_current(ui->gallery);
    ui->img_info = result.info;
    ui->decoded = result.decoded;
    ui->current_is_gif = result.info.format == IV_FMT_GIF;
    if (!result.probed) {
        ui->error_label = lv_label_create(ui->view_root);
        lv_label_set_text(ui->error_label, "无法读取图片或尺寸超限");
        lv_obj_center(ui->error_label);
        update_status(ui);
        return;
    }
    if (ui->current_is_gif) {
        if (ui->img_info.width > IV_GIF_MAX_DIM || ui->img_info.height > IV_GIF_MAX_DIM) {
            ui->error_label = lv_label_create(ui->view_root);
            lv_label_set_text_fmt(ui->error_label, "GIF 尺寸过大 (%dx%d)\n%s",
                                  ui->img_info.width, ui->img_info.height, basename_of(path));
            lv_obj_set_style_text_align(ui->error_label, LV_TEXT_ALIGN_CENTER, 0);
            lv_obj_center(ui->error_label);
            update_status(ui);
            lv_obj_move_foreground(ui->status);
            return;
        }
        ui->image = lv_gif_create(ui->view_root);
        lv_obj_set_size(ui->image, ui->platform->width, ui->platform->height);
        lv_obj_set_pos(ui->image, 0, 0);
        lv_image_set_inner_align(ui->image, LV_IMAGE_ALIGN_CONTAIN);
        lv_gif_set_auto_pause_invisible(ui->image, true);
        lv_gif_set_src(ui->image, ui->lvgl_src);
        ui->gif_paused = false;
        if (!lv_gif_is_loaded(ui->image)) {
            lv_obj_delete(ui->image);
            ui->image = NULL;
            ui->error_label = lv_label_create(ui->view_root);
            lv_label_set_text(ui->error_label, ui->body_font ? "无法解码 GIF" : "Cannot load GIF");
            lv_obj_center(ui->error_label);
        }
        update_status(ui);
        lv_obj_move_foreground(ui->status);
        return;
    }

    /* Preferred fast, memory-safe path: streaming/downsampled RGB565 + EXIF. */
    if (ui->decoded.pixels) {
        memset(&ui->img_dsc, 0, sizeof(ui->img_dsc));
        ui->img_dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
        ui->img_dsc.header.cf = LV_COLOR_FORMAT_RGB565;
        ui->img_dsc.header.w = (uint32_t)ui->decoded.width;
        ui->img_dsc.header.h = (uint32_t)ui->decoded.height;
        ui->img_dsc.header.stride = (uint32_t)ui->decoded.width * 2u;
        ui->img_dsc.data_size = (uint32_t)((size_t)ui->decoded.width * (size_t)ui->decoded.height * 2u);
        ui->img_dsc.data = (const uint8_t *)ui->decoded.pixels;

        ui->header.w = (uint32_t)ui->decoded.orig_w;
        ui->header.h = (uint32_t)ui->decoded.orig_h;
        ui->has_header = true;
        ui->using_decoded = true;

        ui->image = lv_image_create(ui->view_root);
        lv_image_set_src(ui->image, &ui->img_dsc);
        iv_view_set_image_ex(&ui->view, ui->decoded.orig_w, ui->decoded.orig_h,
                             ui->decoded.width, ui->decoded.height);
        apply_view_transform(ui);
        update_status(ui);
        lv_obj_move_foreground(ui->status);
        return;
    }

    /* Fallback to LVGL decoder only for formats not compiled into iv_decode. */
    if (result.error[0] || lv_image_decoder_get_info(ui->lvgl_src, &ui->header) != LV_RESULT_OK) {
        ui->error_label = lv_label_create(ui->view_root);
        lv_label_set_text_fmt(ui->error_label, "%s\n%s",
                              result.error[0] ? result.error : "无法解码", basename_of(path));
        lv_obj_set_style_text_align(ui->error_label, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_center(ui->error_label);
        update_status(ui);
        lv_obj_move_foreground(ui->status);
        return;
    }
    ui->has_header = true;
    ui->image = lv_image_create(ui->view_root);
    lv_image_set_src(ui->image, ui->lvgl_src);
    iv_view_set_image(&ui->view, (int)ui->header.w, (int)ui->header.h);
    apply_view_transform(ui);
    update_status(ui);
    lv_obj_move_foreground(ui->status);
}

static bool browser_open_dir_fade(iv_ui_t *ui, const char *path, const char *select_path)
{
    if (!iv_gallery_open_dir(ui->gallery, path))
        return false;
    bool fade = ui->fade_ready && ui->mode == IV_MODE_BROWSER &&
                ui->platform && ui->platform->display;
    if (fade)
        iv_platform_fade(ui->platform, 0, 255, 75);
    ui->browse_sel = 0;
    if (select_path) {
        for (size_t i = 0; i < ui->gallery->count; ++i) {
            if (strcmp(ui->gallery->paths[i], select_path) == 0) {
                ui->browse_sel = i;
                break;
            }
        }
    }
    refresh_browser(ui);
    if (fade) {
        lv_refr_now(ui->platform->display);
        iv_platform_fade(ui->platform, 255, 0, 75);
    }
    return true;
}

static void close_imu_and_save(iv_ui_t *ui);

static void enter_browser(iv_ui_t *ui)
{
    bool fade = ui->fade_ready && ui->mode != IV_MODE_BROWSER && ui->platform && ui->platform->display;
    if (fade)
        iv_platform_fade(ui->platform, 0, 255, 75);
    cancel_image_load(ui);
    if (ui->gallery->current < ui->gallery->count)
        ui->browse_sel = ui->gallery->current;
    ui->mode = IV_MODE_BROWSER;
    ui->status_notice_until = 0;
    iv_gesture_cancel(&ui->gesture);
    hide_gesture_overlays(ui);
    hide(ui->minimap, true);
    epass_key_indicator_clear(&ui->indicator);
    epass_imu_cursor_set_enabled(&ui->cursor, false);
    epass_imu_cursor_lvgl_sync(&ui->cursor_ov, &ui->cursor);
    close_imu_and_save(ui);
    hide(ui->view_root, true);
    hide(ui->picker.root, false);
    refresh_browser(ui);
    if (fade) {
        lv_refr_now(ui->platform->display);
        iv_platform_fade(ui->platform, 255, 0, 75);
    }
}

static void enter_viewer(iv_ui_t *ui, size_t index)
{
    bool fade = ui->fade_ready && ui->mode != IV_MODE_VIEW && ui->platform && ui->platform->display;
    if (fade)
        iv_platform_fade(ui->platform, 0, 255, 75);
    ui->gallery->current = index;
    ui->mode = IV_MODE_VIEW;
    hide(ui->picker.root, true);
    hide(ui->view_root, false);
    epass_imu_cursor_set_enabled(&ui->cursor, false);
    epass_imu_cursor_lvgl_sync(&ui->cursor_ov, &ui->cursor);
    show_current(ui);
    if (fade) {
        lv_refr_now(ui->platform->display);
        iv_platform_fade(ui->platform, 255, 0, 75);
    }
}

static void toggle_gif_playback(iv_ui_t *ui)
{
    if (!ui->current_is_gif || !ui->image)
        return;
    if (ui->gif_paused) {
        lv_gif_resume(ui->image);
        ui->gif_paused = false;
        show_status_notice(ui, "GIF 继续播放", 1000u);
    } else {
        lv_gif_pause(ui->image);
        ui->gif_paused = true;
        show_status_notice(ui, "GIF 已暂停", 1000u);
    }
}

static void restart_gif_playback(iv_ui_t *ui)
{
    if (!ui->current_is_gif || !ui->image)
        return;
    lv_gif_restart(ui->image);
    lv_gif_resume(ui->image);
    ui->gif_paused = false;
    show_status_notice(ui, "GIF 已重新播放", 1000u);
}

static void enter_cursor_mode(iv_ui_t *ui)
{
    if (ui->current_is_gif) {
        toggle_gif_playback(ui);
        return;
    }
    if (!ui->has_header)
        return;
    ui->mode = IV_MODE_CURSOR;
    ui->status_notice_until = 0;
    epass_key_indicator_clear(&ui->indicator);
    if (ui->imu_online && ui->attitude.ready)
        attitude_recenter(&ui->attitude);
    (void)epass_imu_cal_load(&ui->cal);
    epass_imu_cursor_config_t cfg;
    epass_imu_cursor_default_config(&cfg, ui->platform->width, ui->platform->height);
    epass_imu_cursor_apply_speed(&cfg.range_deg, &cfg.smooth_min_alpha,
                                 &cfg.smooth_max_alpha, ui->cal.cursor_speed);
    epass_imu_cursor_init(&ui->cursor, &cfg);
    epass_imu_cursor_set_enabled(&ui->cursor, true);
    ui->cursor.visible = true;
    ui->cursor.state = IMU_CURSOR_ACTIVE;
    ui->cursor.last_move_ms = lv_tick_get();
    epass_imu_cursor_lvgl_sync(&ui->cursor_ov, &ui->cursor);
    update_status(ui);
}

static void close_imu_and_save(iv_ui_t *ui)
{
    if (ui->cal_dirty && ui->cal.valid && !ui->sensor.demo) {
        (void)epass_imu_cal_save(&ui->cal);
        ui->cal_dirty = false;
    }
    if (ui->imu_online) {
        imu_sensor_close(&ui->sensor);
        ui->imu_online = false;
    }
}

static void exit_cursor_mode(iv_ui_t *ui)
{
    iv_gesture_cancel(&ui->gesture);
    hide_gesture_overlays(ui);
    ui->mode = IV_MODE_VIEW;
    epass_imu_cursor_set_enabled(&ui->cursor, false);
    epass_imu_cursor_lvgl_sync(&ui->cursor_ov, &ui->cursor);
    close_imu_and_save(ui);
    update_status(ui);
}

static void open_image_details(iv_ui_t *ui, const char *path)
{
    struct stat st;
    bool is_dir = (stat(path, &st) == 0 && S_ISDIR(st.st_mode));
    long long bytes = (stat(path, &st) == 0) ? (long long)st.st_size : 0;
    char text[1024];
    if (is_dir) {
        snprintf(text, sizeof(text), "名称：%s\n项目：%zu 项\n路径：%s",
                 basename_of(path), count_dir_entries(path), path);
        epass_details_open(&ui->details, "文件夹详情", text);
        return;
    }
    if (ui->mode != IV_MODE_BROWSER && ui->current_is_gif) {
        int32_t frames = ui->image ? lv_gif_get_frame_count(ui->image) : 0;
        snprintf(text, sizeof(text),
                 "文件名：%s\n格式：GIF 动图\n尺寸：%d x %d\n帧数：%d\n状态：%s\n大小：%.1f KB\n路径：%s",
                 basename_of(path), ui->img_info.width, ui->img_info.height,
                 (int)frames, ui->gif_paused ? "已暂停" : "播放中",
                 (double)bytes / 1024.0, path);
    } else if (ui->mode != IV_MODE_BROWSER && ui->has_header) {
        if (ui->using_decoded) {
            snprintf(text, sizeof(text),
                     "文件名：%s\n格式：%s\n原始：%u x %u\n预览：%d x %d (%.1f MB)\nEXIF 方向：%d\n大小：%.1f KB\n缩放：%d%%\n旋转：%d°\n路径：%s",
                     basename_of(path), iv_format_name(ui->decoded.format),
                     (unsigned)ui->header.w, (unsigned)ui->header.h,
                     ui->decoded.width, ui->decoded.height,
                     (double)((size_t)ui->decoded.width * (size_t)ui->decoded.height * 2u) / 1048576.0,
                     ui->decoded.exif_orient, (double)bytes / 1024.0,
                     (int)lroundf(iv_view_buffer_scale(&ui->view) * 100.0f), ui->view.rot_deg, path);
        } else {
            snprintf(text, sizeof(text),
                     "文件名：%s\n分辨率：%u x %u\n大小：%.1f KB\n缩放：%d%%\n旋转：%d°\n路径：%s",
                     basename_of(path), (unsigned)ui->header.w, (unsigned)ui->header.h,
                     (double)bytes / 1024.0, (int)lroundf(iv_view_buffer_scale(&ui->view) * 100.0f),
                     ui->view.rot_deg, path);
        }
    } else {
        iv_img_info_t info;
        if (iv_probe_image(path, &info)) {
            snprintf(text, sizeof(text),
                     "文件名：%s\n格式：%s\n尺寸：%d x %d\nEXIF 方向：%d\n大小：%.1f KB\n路径：%s",
                     basename_of(path), iv_format_name(info.format),
                     info.oriented_w, info.oriented_h, info.exif_orient,
                     (double)bytes / 1024.0, path);
        } else {
            snprintf(text, sizeof(text), "文件名：%s\n大小：%.1f KB\n路径：%s",
                     basename_of(path), (double)bytes / 1024.0, path);
        }
    }
    epass_details_open(&ui->details, "图片详情", text);
}

static void open_view_menu(iv_ui_t *ui)
{
    const char *items[8];
    size_t n = 0;
    if (ui->current_is_gif && ui->image) {
        ui->menu_actions[n] = VACT_GIF_TOGGLE;
        items[n++] = ui->gif_paused ? "继续播放 GIF" : "暂停 GIF";
        ui->menu_actions[n] = VACT_GIF_RESTART;
        items[n++] = "重新播放 GIF";
    } else if (!ui->current_is_gif && ui->has_header) {
        ui->menu_actions[n] = VACT_CURSOR; items[n++] = "光标模式";
        ui->menu_actions[n] = VACT_FIT;    items[n++] = "适应屏幕";
        ui->menu_actions[n] = VACT_1TO1;   items[n++] = "1:1 / Fit";
        ui->menu_actions[n] = VACT_ROTATE; items[n++] = "旋转 90°";
    }
    ui->menu_actions[n] = VACT_STATUS;
    items[n++] = ui->status_visible ? "隐藏状态栏" : "显示状态栏";
    ui->menu_actions[n] = VACT_DETAILS;
    items[n++] = "图片详情";
    ui->menu_actions[n] = ACT_NONE;
    items[n++] = "返回";
    epass_key_indicator_clear(&ui->indicator);
    epass_popup_menu_open(&ui->popup, basename_of(iv_gallery_current(ui->gallery)),
                          NULL, items, n, 0, 0, MENU_VIEW_TAG);
}

static void open_browser_menu(iv_ui_t *ui)
{
    const char *items[8];
    size_t n = 0;
    bool has_sel = ui->gallery->count > 0 && ui->browse_sel < ui->gallery->count;
    bool sel_is_dir = has_sel && ui->gallery->is_dir && ui->gallery->is_dir[ui->browse_sel];
    if (has_sel) {
        ui->menu_actions[n] = BACT_OPEN;
        items[n++] = "打开";
        ui->menu_actions[n] = BACT_DETAILS;
        items[n++] = sel_is_dir ? "文件夹详情" : "图片详情";
    }
    ui->menu_actions[n] = BACT_REFRESH;
    items[n++] = "刷新目录";
    if (strcmp(ui->gallery->dir, "/sd") != 0 && access("/sd", R_OK | X_OK) == 0) {
        ui->menu_actions[n] = BACT_ROOT_SD;
        items[n++] = "浏览 /sd";
    }
    ui->menu_actions[n] = ACT_NONE;
    items[n++] = "返回";
    epass_key_indicator_clear(&ui->indicator);
    epass_popup_menu_open(&ui->popup,
                          has_sel ? basename_of(ui->gallery->paths[ui->browse_sel]) : "图片查看器",
                          NULL, items, n, 0, 0, MENU_BROWSER_TAG);
}

static void apply_gesture_action(iv_ui_t *ui, const iv_gesture_result_t *r)
{
    switch (r->action) {
    case IV_ACT_BOX_ZOOM:
        if (iv_view_zoom_box(&ui->view, r->x0, r->y0, r->x1, r->y1))
            apply_view_transform(ui);
        break;
    case IV_ACT_FIT:
        iv_view_fit(&ui->view);
        apply_view_transform(ui);
        break;
    case IV_ACT_ZOOM_IN:
        iv_view_zoom_at(&ui->view, 1.5f, (float)r->x0, (float)r->y0);
        apply_view_transform(ui);
        break;
    case IV_ACT_ZOOM_OUT:
        iv_view_zoom_at(&ui->view, 1.0f / 1.5f, (float)r->x0, (float)r->y0);
        apply_view_transform(ui);
        break;
    case IV_ACT_PREV_IMG:
        if (iv_gallery_prev(ui->gallery))
            show_current(ui);
        break;
    case IV_ACT_NEXT_IMG:
        if (iv_gallery_next(ui->gallery))
            show_current(ui);
        break;
    case IV_ACT_ROTATE_CW:
        iv_view_rotate_cw(&ui->view);
        apply_view_transform(ui);
        break;
    case IV_ACT_TOGGLE_1TO1:
        iv_view_toggle_1to1(&ui->view, (float)r->x0, (float)r->y0);
        apply_view_transform(ui);
        break;
    case IV_ACT_PAN:
    case IV_ACT_NONE:
    default:
        break;
    }
}

static void handle_popup_result(iv_ui_t *ui, epass_dialog_result_t res)
{
    if (res < EPASS_DIALOG_ITEM_BASE) return;
    int idx = (int)res - EPASS_DIALOG_ITEM_BASE;
    if (idx < 0 || idx >= 8) return;
    int act = ui->menu_actions[idx];
    switch (act) {
    case VACT_CURSOR: enter_cursor_mode(ui); break;
    case VACT_FIT: iv_view_fit(&ui->view); apply_view_transform(ui); break;
    case VACT_1TO1:
        iv_view_toggle_1to1(&ui->view, ui->platform->width * 0.5f, ui->platform->height * 0.5f);
        apply_view_transform(ui);
        break;
    case VACT_ROTATE: iv_view_rotate_cw(&ui->view); apply_view_transform(ui); break;
    case VACT_STATUS:
        ui->status_visible = !ui->status_visible;
        ui->status_notice_until = 0;
        hide(ui->status, !ui->status_visible);
        update_minimap(ui);
        break;
    case VACT_DETAILS:
        open_image_details(ui, iv_gallery_current(ui->gallery));
        break;
    case VACT_GIF_TOGGLE:
        toggle_gif_playback(ui);
        break;
    case VACT_GIF_RESTART:
        restart_gif_playback(ui);
        break;
    case BACT_OPEN:
        if (ui->browse_sel < ui->gallery->count) {
            if (ui->gallery->is_dir && ui->gallery->is_dir[ui->browse_sel]) {
                char target[PATH_MAX];
                snprintf(target, sizeof(target), "%s", ui->gallery->paths[ui->browse_sel]);
                (void)browser_open_dir_fade(ui, target, NULL);
            } else {
                enter_viewer(ui, ui->browse_sel);
            }
        }
        break;
    case BACT_DETAILS:
        if (ui->browse_sel < ui->gallery->count)
            open_image_details(ui, ui->gallery->paths[ui->browse_sel]);
        break;
    case BACT_REFRESH: {
        char cur_dir[PATH_MAX];
        snprintf(cur_dir, sizeof(cur_dir), "%s", ui->gallery->dir);
        if (iv_gallery_open_dir(ui->gallery, cur_dir))
            refresh_browser(ui);
        break;
    }
    case BACT_ROOT_SD:
        snprintf(ui->root_dir, sizeof(ui->root_dir), "/sd");
        (void)browser_open_dir_fade(ui, "/sd", NULL);
        break;
    default:
        break;
    }
}

void iv_ui_handle_event(iv_ui_t *ui, const hal_input_event_t *event)
{
    if (!ui || !event) return;
    if (ui->loading && event->key == HAL_KEY_3) return;
    if (ui->details.visible) {
        epass_details_handle_event(&ui->details, event);
        return;
    }
    if (ui->popup.visible) {
        epass_dialog_result_t r = epass_popup_menu_handle_event(&ui->popup, event);
        if (r >= EPASS_DIALOG_ITEM_BASE || r == EPASS_DIALOG_CANCEL) {
            epass_key_indicator_clear(&ui->indicator);
            handle_popup_result(ui, r);
        }
        return;
    }

    if (ui->mode == IV_MODE_CURSOR) {
        if (event->repeat) return;
        if (event->key == HAL_KEY_4 && event->pressed) {
            exit_cursor_mode(ui);
            return;
        }
        iv_drag_kind_t kind = event->key == HAL_KEY_1 ? IV_DRAG_ZOOM
                            : event->key == HAL_KEY_2 ? IV_DRAG_QUICK
                            : event->key == HAL_KEY_3 ? IV_DRAG_PAN
                            : IV_DRAG_NONE;
        if (kind == IV_DRAG_NONE) return;
        if (event->pressed) {
            if (ui->gesture.drag != IV_DRAG_NONE || ui->key3_tap_only)
                return;
            if (kind == IV_DRAG_PAN && !iv_view_can_pan(&ui->view)) {
                ui->key3_tap_only = true;
                return;
            }
            ui->key3_tap_only = false;
            iv_gesture_begin(&ui->gesture, kind, ui->cursor.x, ui->cursor.y);
            if (kind == IV_DRAG_PAN) {
                ui->cursor.state = IMU_CURSOR_KEY_HOLD;
                ui->cursor.visible = true;
            }
            place_gesture_anchor(ui);
            sync_gesture_overlays(ui);
            epass_imu_cursor_lvgl_sync(&ui->cursor_ov, &ui->cursor);
        } else if (kind == IV_DRAG_PAN && ui->key3_tap_only) {
            ui->key3_tap_only = false;
            ui->status_visible = !ui->status_visible;
            ui->status_notice_until = 0;
            hide(ui->status, !ui->status_visible);
            update_minimap(ui);
        } else if (ui->gesture.drag == kind) {
            bool did_pan = (kind == IV_DRAG_PAN && ui->gesture.pan_moved);
            iv_gesture_result_t r = iv_gesture_end(&ui->gesture, ui->cursor.x, ui->cursor.y);
            if (kind == IV_DRAG_PAN) {
                ui->cursor.state = IMU_CURSOR_ACTIVE;
                if (did_pan) {
                    apply_view_transform(ui);
                } else {
                    /* Deadzone KEY3 tap toggles status bar + mini-map together. */
                    ui->status_visible = !ui->status_visible;
                    ui->status_notice_until = 0;
                    hide(ui->status, !ui->status_visible);
                    update_minimap(ui);
                }
            }
            hide_gesture_overlays(ui);
            epass_imu_cursor_lvgl_sync(&ui->cursor_ov, &ui->cursor);
            if (kind != IV_DRAG_PAN)
                apply_gesture_action(ui, &r);
        }
        return;
    }

    if (ui->mode == IV_MODE_VIEW) {
        if (event->repeat) return;
        const char *short_act = event->key == HAL_KEY_1 ? "上一张"
                              : event->key == HAL_KEY_2 ? "下一张"
                              : event->key == HAL_KEY_3 ? (ui->current_is_gif ? (ui->gif_paused ? "继续" : "暂停") : "光标模式")
                              : "返回";
        const char *hold_act = event->key == HAL_KEY_3 ? "菜单" : NULL;
        epass_key_indicator_event(&ui->indicator, event, short_act, hold_act, EPASS_KEY_HOLD_MS);
        if (event->key == HAL_KEY_1 && event->pressed) {
            if (iv_gallery_prev(ui->gallery)) show_current(ui);
        } else if (event->key == HAL_KEY_2 && event->pressed) {
            if (iv_gallery_next(ui->gallery)) show_current(ui);
        } else if (event->key == HAL_KEY_3) {
            if (event->pressed) {
                ui->enter_down = true;
                ui->enter_long_fired = false;
                ui->enter_down_at = lv_tick_get();
            } else if (ui->enter_down) {
                bool was_long = ui->enter_long_fired;
                ui->enter_down = false;
                if (!was_long) enter_cursor_mode(ui);
            }
        } else if (event->key == HAL_KEY_4 && event->pressed) {
            if (ui->external_open) ui->should_exit = true;
            else enter_browser(ui);
        }
        return;
    }

    /* IV_MODE_BROWSER */
    {
        const char *short_act = event->key == HAL_KEY_1 ? "上一项"
                              : event->key == HAL_KEY_2 ? "下一项"
                              : event->key == HAL_KEY_3 ? "打开"
                              : "返回";
        const char *hold_act = event->key == HAL_KEY_3 ? "操作" : NULL;
        epass_key_indicator_event(&ui->indicator, event, short_act, hold_act, EPASS_KEY_HOLD_MS);
    }
    if (event->key == HAL_KEY_1 || event->key == HAL_KEY_2) {
        if (!event->pressed || !ui->gallery->count) return;
        int step = event->repeat ? EPASS_BROWSE_REPEAT_STEP : 1;
        int dir = event->key == HAL_KEY_1 ? -step : step;
        int n = (int)ui->gallery->count;
        int next = ((int)ui->browse_sel + dir) % n;
        if (next < 0) next += n;
        ui->browse_sel = (size_t)next;
        refresh_browser(ui);
    } else if (event->key == HAL_KEY_3) {
        if (event->pressed && !event->repeat) {
            ui->enter_down = true;
            ui->enter_long_fired = false;
            ui->enter_down_at = lv_tick_get();
        } else if (!event->pressed && ui->enter_down) {
            bool was_long = ui->enter_long_fired;
            ui->enter_down = false;
            if (!was_long && ui->browse_sel < ui->gallery->count) {
                if (ui->gallery->is_dir && ui->gallery->is_dir[ui->browse_sel]) {
                    char target[PATH_MAX];
                    snprintf(target, sizeof(target), "%s", ui->gallery->paths[ui->browse_sel]);
                    (void)browser_open_dir_fade(ui, target, NULL);
                } else {
                    enter_viewer(ui, ui->browse_sel);
                }
            }
        }
    } else if (event->key == HAL_KEY_4 && event->pressed && !event->repeat) {
        if (strcmp(ui->gallery->dir, ui->root_dir) != 0 &&
            strcmp(ui->gallery->dir, "/") != 0) {
            char prev_dir[PATH_MAX], parent[PATH_MAX];
            snprintf(prev_dir, sizeof(prev_dir), "%s", ui->gallery->dir);
            snprintf(parent, sizeof(parent), "%s", ui->gallery->dir);
            char *slash = strrchr(parent, '/');
            if (slash) {
                if (slash == parent) slash[1] = '\0';
                else *slash = '\0';
                if (browser_open_dir_fade(ui, parent, prev_dir))
                    return;
            }
        }
        ui->should_exit = true;
    }
}

void iv_ui_tick(iv_ui_t *ui, uint32_t now_ms)
{
    if (!ui) return;
    if (ui->loading) poll_image_load(ui);
    epass_key_indicator_tick(&ui->indicator);
    if (ui->details.visible) { epass_details_tick(&ui->details); return; }
    if (ui->popup.visible) { epass_popup_menu_tick(&ui->popup); return; }

    if (ui->enter_down && !ui->enter_long_fired &&
        (int32_t)(now_ms - ui->enter_down_at) >= (int32_t)EPASS_KEY_HOLD_MS) {
        ui->enter_long_fired = true;
        ui->enter_down = false;
        if (ui->mode == IV_MODE_VIEW) open_view_menu(ui);
        else if (ui->mode == IV_MODE_BROWSER) open_browser_menu(ui);
    }

    if (ui->status_notice_until && (int32_t)(now_ms - ui->status_notice_until) >= 0) {
        ui->status_notice_until = 0;
        hide(ui->status, !ui->status_visible);
        update_status(ui);
    }

    if (ui->mode != IV_MODE_CURSOR)
        return;

    if (!ui->imu_online) {
        if ((int32_t)(now_ms - ui->next_imu_probe) >= 0) {
            ui->next_imu_probe = now_ms + 1500u;
            if (imu_sensor_open(&ui->sensor)) {
                ui->imu_online = true;
                (void)epass_imu_cal_load(&ui->cal);
                epass_imu_cursor_apply_speed(&ui->cursor.cfg.range_deg,
                                             &ui->cursor.cfg.smooth_min_alpha,
                                             &ui->cursor.cfg.smooth_max_alpha,
                                             ui->cal.cursor_speed);
                vec3_t a = {0, 0, 9.80665f}, g = {0};
                (void)imu_sensor_read(&ui->sensor, &a, &g);
                attitude_init_with_bias(&ui->attitude, ui->cal.gyro_bias, sensor_to_board(a));
                ui->prev_sample_ms = 0;
                update_status(ui);
            }
        }
        return;
    }

    vec3_t raw_a, raw_g;
    if (!imu_sensor_read(&ui->sensor, &raw_a, &raw_g)) {
        imu_sensor_close(&ui->sensor);
        ui->imu_online = false;
        ui->next_imu_probe = now_ms + 1500u;
        update_status(ui);
        return;
    }
    float dt = ui->prev_sample_ms ? (float)(now_ms - ui->prev_sample_ms) / 1000.0f : 0.016f;
    ui->prev_sample_ms = now_ms;
    vec3_t ba = sensor_to_board(raw_a);
    vec3_t bg = sensor_to_board(raw_g);
    attitude_update(&ui->attitude, ba, bg, dt);
    if (!ui->sensor.demo && attitude_track_bias(&ui->attitude, ba, bg, dt)) {
        ui->cal.gyro_bias = ui->attitude.bias;
        ui->cal.valid = true;
        ui->cal_dirty = true;
    }

    /* Option A: Lie-algebra quaternion delta in the reference screen's own axes
     * (initial-pose independent, ignores in-plane twist delta.z). */
    vec3_t ctilt = attitude_relative_cursor_deg(&ui->attitude);
    epass_imu_cursor_apply_direction(&ctilt, ui->cal.cursor_invert);
    float gyro_dps = sqrtf(bg.x * bg.x + bg.y * bg.y + bg.z * bg.z) * 57.29577951f;
    bool changed = epass_imu_cursor_update(&ui->cursor, ctilt.x, ctilt.y, gyro_dps, dt, now_ms);
    if (changed) {
        if (ui->gesture.drag != IV_DRAG_NONE) {
            iv_gesture_result_t r = iv_gesture_move(&ui->gesture, ui->cursor.x, ui->cursor.y);
            if (r.action == IV_ACT_PAN && (r.pan_dx || r.pan_dy) && iv_view_can_pan(&ui->view)) {
                /* Accumulate pan offset during drag and commit image render once on release. */
                iv_view_pan(&ui->view, (float)r.pan_dx, (float)r.pan_dy);
            }
            sync_gesture_overlays(ui);
        }
        epass_imu_cursor_lvgl_sync(&ui->cursor_ov, &ui->cursor);
    }
}

iv_ui_t *iv_ui_create(iv_platform_t *platform, iv_gallery_t *gallery,
                      bool start_in_browser, const char *root_dir)
{
    iv_ui_t *ui = calloc(1, sizeof(*ui));
    if (!ui) return NULL;
    if (pthread_mutex_init(&ui->load_mu, NULL) != 0) {
        free(ui);
        return NULL;
    }
    if (pthread_cond_init(&ui->load_cv, NULL) != 0) {
        pthread_mutex_destroy(&ui->load_mu);
        free(ui);
        return NULL;
    }
    if (pthread_create(&ui->loader, NULL, image_loader, ui) != 0) {
        pthread_cond_destroy(&ui->load_cv);
        pthread_mutex_destroy(&ui->load_mu);
        free(ui);
        return NULL;
    }
    ui->platform = platform;
    ui->gallery = gallery;
    ui->external_open = !start_in_browser;
    ui->status_visible = true;
    snprintf(ui->root_dir, sizeof(ui->root_dir), "%s", root_dir && *root_dir ? root_dir : "/sd");

    iv_view_init(&ui->view, platform->width, platform->height);
    iv_gesture_init(&ui->gesture);
    epass_imu_cursor_config_t cfg;
    epass_imu_cursor_default_config(&cfg, platform->width, platform->height);
    epass_imu_cursor_init(&ui->cursor, &cfg);

    lv_obj_set_style_bg_color(lv_screen_active(), lv_color_black(), 0);
    lv_obj_set_style_bg_opa(lv_screen_active(), LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(lv_screen_active(), lv_color_white(), 0);

    ui->body_font = load_font(sy(ui, 18));
    ui->small_font = ui->body_font ? load_font(sy(ui, 14)) : NULL;
    ui->body = ui->body_font ? ui->body_font : LV_FONT_DEFAULT;
    ui->small = ui->small_font ? ui->small_font : ui->body;

    epass_picker_init(&ui->picker, lv_screen_active(), platform->width, platform->height,
                      "图片查看器", ui->body, ui->small);
    ui->view_root = epass_panel(lv_screen_active(), 0, 0, platform->width, platform->height, 0, 0x000000);
    lv_obj_set_style_text_color(ui->view_root, lv_color_white(), 0);

    ui->placeholder = lv_label_create(ui->view_root);
    lv_obj_set_style_text_font(ui->placeholder, ui->body, 0);
    lv_obj_set_style_text_color(ui->placeholder, lv_color_hex(EPASS_COL_SUBTEXT), 0);
    lv_label_set_text(ui->placeholder, ui->body_font ? "正在加载图片" : "Loading image");
    lv_obj_center(ui->placeholder);
    lv_obj_add_event_cb(ui->placeholder, placeholder_drawn, LV_EVENT_DRAW_POST, ui);
    hide(ui->placeholder, true);

    ui->status = lv_label_create(ui->view_root);
    lv_obj_set_width(ui->status, platform->width);
    lv_obj_align(ui->status, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_pad_all(ui->status, sx(ui, 6), 0);
    lv_obj_set_style_text_font(ui->status, ui->small, 0);
    lv_obj_set_style_bg_color(ui->status, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(ui->status, LV_OPA_70, 0);
    lv_obj_set_style_text_color(ui->status, lv_color_white(), 0);
    lv_label_set_long_mode(ui->status, LV_LABEL_LONG_DOT);
    lv_obj_set_style_max_height(ui->status,
                                lv_font_get_line_height(ui->small) + sx(ui, 12), 0);

    /* Lightweight top-right Mini-map wireframe (visible only when zoomed > 1.05x). */
    ui->minimap = lv_obj_create(ui->view_root);
    lv_obj_remove_style_all(ui->minimap);
    lv_obj_set_style_bg_color(ui->minimap, lv_color_hex(EPASS_COL_HEADER), 0);
    lv_obj_set_style_bg_opa(ui->minimap, LV_OPA_60, 0);
    lv_obj_set_style_border_width(ui->minimap, 1, 0);
    lv_obj_set_style_border_color(ui->minimap, lv_color_hex(EPASS_COL_CARD_BORDER), 0);
    lv_obj_remove_flag(ui->minimap, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    ui->minimap_rect = lv_obj_create(ui->minimap);
    lv_obj_remove_style_all(ui->minimap_rect);
    lv_obj_set_style_bg_color(ui->minimap_rect, lv_color_hex(EPASS_COL_ACCENT), 0);
    lv_obj_set_style_bg_opa(ui->minimap_rect, LV_OPA_20, 0);
    lv_obj_set_style_border_width(ui->minimap_rect, 1, 0);
    lv_obj_set_style_border_color(ui->minimap_rect, lv_color_hex(EPASS_COL_ACCENT), 0);
    lv_obj_remove_flag(ui->minimap_rect, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    hide(ui->minimap, true);

    /* Fixed anchor coordinate lines shown when a drag starts. */
    ui->anchor_h = epass_panel(lv_layer_top(), 0, 0, platform->width, 1, 0, EPASS_COL_WARN);
    lv_obj_set_style_bg_opa(ui->anchor_h, LV_OPA_70, 0);
    ui->anchor_v = epass_panel(lv_layer_top(), 0, 0, 1, platform->height, 0, EPASS_COL_WARN);
    lv_obj_set_style_bg_opa(ui->anchor_v, LV_OPA_70, 0);
    ui->anchor_dot = epass_panel(lv_layer_top(), 0, 0, 7, 7, 3, EPASS_COL_WARN);
    ui->drag_line = lv_line_create(lv_layer_top());
    lv_obj_set_style_line_color(ui->drag_line, lv_color_hex(EPASS_COL_WARN), 0);
    lv_obj_set_style_line_width(ui->drag_line, 2, 0);
    lv_obj_set_style_line_opa(ui->drag_line, LV_OPA_90, 0);
    lv_obj_set_style_line_rounded(ui->drag_line, true, 0);
    lv_obj_remove_flag(ui->drag_line, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    ui->zoom_box = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(ui->zoom_box);
    lv_obj_set_style_bg_color(ui->zoom_box, lv_color_hex(EPASS_COL_ACCENT), 0);
    lv_obj_set_style_bg_opa(ui->zoom_box, LV_OPA_20, 0);
    lv_obj_set_style_border_width(ui->zoom_box, 2, 0);
    lv_obj_set_style_border_color(ui->zoom_box, lv_color_hex(EPASS_COL_ACCENT), 0);
    lv_obj_remove_flag(ui->zoom_box, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    ui->gesture_hint = lv_label_create(lv_layer_top());
    lv_obj_set_style_text_font(ui->gesture_hint, ui->small, 0);
    lv_obj_set_style_text_color(ui->gesture_hint, lv_color_hex(EPASS_COL_TEXT), 0);
    lv_obj_set_style_bg_color(ui->gesture_hint, lv_color_hex(EPASS_COL_HEADER), 0);
    lv_obj_set_style_bg_opa(ui->gesture_hint, LV_OPA_90, 0);
    lv_obj_set_style_pad_hor(ui->gesture_hint, 6, 0);
    lv_obj_set_style_pad_ver(ui->gesture_hint, 3, 0);
    lv_obj_set_style_radius(ui->gesture_hint, 4, 0);
    hide_gesture_overlays(ui);

    epass_popup_menu_init(&ui->popup, platform->width, platform->height, ui->body, ui->small);
    epass_details_init(&ui->details, platform->width, platform->height, ui->body, ui->small);
    epass_key_indicator_init(&ui->indicator, ui->body, ui->small);
    epass_imu_cursor_lvgl_init(&ui->cursor_ov);

    if (start_in_browser) enter_browser(ui);
    else enter_viewer(ui, gallery->current);
    ui->fade_ready = true;
    return ui;
}

bool iv_ui_should_exit(const iv_ui_t *ui) { return ui->should_exit; }

void iv_ui_destroy(iv_ui_t *ui)
{
    if (!ui) return;
    pthread_mutex_lock(&ui->load_mu);
    ui->load_stop = true;
    pthread_cond_signal(&ui->load_cv);
    pthread_mutex_unlock(&ui->load_mu);
    pthread_join(ui->loader, NULL);
    iv_decoded_free(&ui->load_result.decoded);
    pthread_cond_destroy(&ui->load_cv);
    pthread_mutex_destroy(&ui->load_mu);
    lv_obj_delete(ui->placeholder);
    if (ui->cal_dirty && ui->cal.valid && !ui->sensor.demo)
        (void)epass_imu_cal_save(&ui->cal);
    if (ui->imu_online)
        imu_sensor_close(&ui->sensor);
    epass_imu_cursor_lvgl_deinit(&ui->cursor_ov);
    epass_key_indicator_deinit(&ui->indicator);
    epass_details_deinit(&ui->details);
    epass_popup_menu_deinit(&ui->popup);
    if (ui->image) {
        if (ui->using_decoded)
            lv_image_cache_drop(&ui->img_dsc);
        else
            lv_image_cache_drop(ui->lvgl_src);
        lv_obj_delete(ui->image);
    }
    iv_decoded_free(&ui->decoded);
    if (ui->small_font) lv_freetype_font_delete(ui->small_font);
    if (ui->body_font) lv_freetype_font_delete(ui->body_font);
    free(ui);
}
