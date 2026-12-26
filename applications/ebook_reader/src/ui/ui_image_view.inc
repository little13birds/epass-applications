/* ---------- interactive image viewer (reuses image_viewer core) ---------- */

enum {
    EIMG_ACT_NONE = 0,
    EIMG_ACT_CURSOR,
    EIMG_ACT_FIT,
    EIMG_ACT_1TO1,
    EIMG_ACT_ROTATE,
    EIMG_ACT_STATUS,
};

static void img_hide_gesture_overlays(ebook_ui_t *ui)
{
    hide(ui->img_anchor_h, true);
    hide(ui->img_anchor_v, true);
    hide(ui->img_anchor_dot, true);
    hide(ui->img_drag_line, true);
    hide(ui->img_zoom_box, true);
    hide(ui->img_gesture_hint, true);
    ui->img_shown_hint_action = -1;
}

static void img_update_status(ebook_ui_t *ui)
{
    if (!ui->img_status)
        return;
    char text[160];
    const char *tag = !ui->img_cursor_mode ? ""
                    : ui->img_imu_online ? tr(ui, "[光标] ", "[Cursor] ")
                                         : tr(ui, "[等待 IMU] ", "[Wait IMU] ");
    int pct = (int)lroundf(iv_view_buffer_scale(&ui->img_view) * 100.0f);
    const char *ds = (ui->img_w < ui->img_orig_w || ui->img_h < ui->img_orig_h)
                     ? tr(ui, " 降采样", " DS") : "";
    if (ui->img_count > 1) {
        snprintf(text, sizeof text, "%s%zu/%zu · %d%%%s · %d° · %dx%d",
                 tag, ui->img_index + 1, ui->img_count, pct, ds,
                 ui->img_view.rot_deg, ui->img_orig_w, ui->img_orig_h);
    } else {
        snprintf(text, sizeof text, "%s%d%%%s · %d° · %dx%d",
                 tag, pct, ds, ui->img_view.rot_deg, ui->img_orig_w, ui->img_orig_h);
    }
    lv_label_set_text(ui->img_status, text);
}

static void img_update_minimap(ebook_ui_t *ui)
{
    if (!ui->img_minimap || !ui->img_minimap_rect)
        return;
    if (!ui->img_status_visible || !ui->image_view_open || !ui->image_view_pixels ||
        !iv_view_can_pan(&ui->img_view) || ui->img_view.zoom <= 1.05f) {
        hide(ui->img_minimap, true);
        return;
    }
    int ix = 0, iy = 0, iw = 0, ih = 0;
    iv_view_screen_rect(&ui->img_view, &ix, &iy, &iw, &ih);
    if (iw <= 0 || ih <= 0) {
        hide(ui->img_minimap, true);
        return;
    }
    const int mw = epass_sx(ui->width, 44);
    const int mh = epass_sy(ui->height, 64);
    int fw = mw, fh = mh;
    if ((int64_t)iw * mh >= (int64_t)ih * mw) {
        fh = (int)((int64_t)ih * mw / iw);
        if (fh < 8) fh = 8;
    } else {
        fw = (int)((int64_t)iw * mh / ih);
        if (fw < 8) fw = 8;
    }
    lv_obj_set_size(ui->img_minimap, fw, fh);
    lv_obj_set_pos(ui->img_minimap, ui->width - fw - epass_sx(ui->width, 10),
                   epass_sy(ui->height, 10));

    int vx0 = (int)((int64_t)(-ix) * fw / iw);
    int vy0 = (int)((int64_t)(-iy) * fh / ih);
    int vw = (int)((int64_t)ui->width * fw / iw);
    int vh = (int)((int64_t)ui->height * fh / ih);
    if (vx0 < 0) vx0 = 0;
    if (vy0 < 0) vy0 = 0;
    if (vw > fw - vx0) vw = fw - vx0;
    if (vh > fh - vy0) vh = fh - vy0;
    if (vw < 4) vw = 4;
    if (vh < 4) vh = 4;
    lv_obj_set_pos(ui->img_minimap_rect, vx0, vy0);
    lv_obj_set_size(ui->img_minimap_rect, vw, vh);
    hide(ui->img_minimap, false);
    lv_obj_move_foreground(ui->img_minimap);
}

static void img_apply_transform(ebook_ui_t *ui)
{
    if (!ui->image_view_image || !ui->image_view_pixels ||
        ui->img_w <= 0 || ui->img_h <= 0 || ui->img_orig_w <= 0)
        return;
    float s = iv_view_buffer_scale(&ui->img_view);
    int lv_scale = (int)lroundf(s * 256.0f);
    if (lv_scale < 8) lv_scale = 8;
    if (lv_scale > 8192) lv_scale = 8192;
    int px = (ui->width - ui->img_w) / 2 + (int)lroundf(ui->img_view.pan_x);
    int py = (ui->height - ui->img_h) / 2 + (int)lroundf(ui->img_view.pan_y);

    bool geom_changed = !ui->img_transform_valid ||
                        lv_scale != ui->img_last_lv_scale ||
                        ui->img_view.rot_deg != ui->img_last_rot_deg ||
                        ui->img_w != ui->img_last_buf_w ||
                        ui->img_h != ui->img_last_buf_h;
    bool pos_changed = !ui->img_transform_valid ||
                       px != ui->img_last_pos_x ||
                       py != ui->img_last_pos_y;
    if (!geom_changed && !pos_changed)
        return;
    if (geom_changed) {
        lv_image_set_inner_align(ui->image_view_image, LV_IMAGE_ALIGN_CENTER);
        lv_image_set_pivot(ui->image_view_image, ui->img_w / 2, ui->img_h / 2);
        lv_image_set_scale(ui->image_view_image, (uint32_t)lv_scale);
        lv_image_set_rotation(ui->image_view_image, ui->img_view.rot_deg * 10);
        lv_obj_set_size(ui->image_view_image, ui->img_w, ui->img_h);
        ui->img_last_lv_scale = lv_scale;
        ui->img_last_rot_deg = ui->img_view.rot_deg;
        ui->img_last_buf_w = ui->img_w;
        ui->img_last_buf_h = ui->img_h;
        img_update_status(ui);
    }
    if (pos_changed) {
        lv_obj_set_pos(ui->image_view_image, px, py);
        ui->img_last_pos_x = px;
        ui->img_last_pos_y = py;
    }
    ui->img_transform_valid = true;
    img_update_minimap(ui);
}

static void img_place_anchor(ebook_ui_t *ui)
{
    int ax = ui->img_gesture.anchor_x;
    int ay = ui->img_gesture.anchor_y;
    lv_obj_set_pos(ui->img_anchor_h, 0, ay);
    lv_obj_set_size(ui->img_anchor_h, ui->width, 1);
    lv_obj_set_pos(ui->img_anchor_v, ax, 0);
    lv_obj_set_size(ui->img_anchor_v, 1, ui->height);
    lv_obj_set_pos(ui->img_anchor_dot, ax - 3, ay - 3);
    ui->img_drag_pts[0] = (lv_point_precise_t){ (lv_value_precise_t)ax, (lv_value_precise_t)ay };
    ui->img_drag_pts[1] = (lv_point_precise_t){ (lv_value_precise_t)ax, (lv_value_precise_t)ay };
    lv_line_set_points(ui->img_drag_line, ui->img_drag_pts, 2);
    hide(ui->img_anchor_h, false);
    hide(ui->img_anchor_v, false);
    hide(ui->img_anchor_dot, false);
    hide(ui->img_drag_line, false);
}

static void img_sync_gesture_overlays(ebook_ui_t *ui)
{
    if (!ui->img_cursor_mode || ui->img_gesture.drag == IV_DRAG_NONE) {
        img_hide_gesture_overlays(ui);
        return;
    }
    ui->img_drag_pts[0] = (lv_point_precise_t){
        (lv_value_precise_t)ui->img_gesture.anchor_x,
        (lv_value_precise_t)ui->img_gesture.anchor_y
    };
    ui->img_drag_pts[1] = (lv_point_precise_t){
        (lv_value_precise_t)ui->img_gesture.cur_x,
        (lv_value_precise_t)ui->img_gesture.cur_y
    };
    lv_line_set_points(ui->img_drag_line, ui->img_drag_pts, 2);
    hide(ui->img_drag_line, false);
    if (iv_gesture_show_box(&ui->img_gesture)) {
        int x0 = ui->img_gesture.anchor_x < ui->img_gesture.cur_x
                     ? ui->img_gesture.anchor_x : ui->img_gesture.cur_x;
        int y0 = ui->img_gesture.anchor_y < ui->img_gesture.cur_y
                     ? ui->img_gesture.anchor_y : ui->img_gesture.cur_y;
        int w = abs(ui->img_gesture.cur_x - ui->img_gesture.anchor_x);
        int h = abs(ui->img_gesture.cur_y - ui->img_gesture.anchor_y);
        lv_obj_set_pos(ui->img_zoom_box, x0, y0);
        lv_obj_set_size(ui->img_zoom_box, w > 1 ? w : 1, h > 1 ? h : 1);
        hide(ui->img_zoom_box, false);
    } else {
        hide(ui->img_zoom_box, true);
    }

    iv_gesture_action_t act = iv_gesture_preview(&ui->img_gesture);
    if ((int)act != ui->img_shown_hint_action) {
        ui->img_shown_hint_action = (int)act;
        lv_label_set_text(ui->img_gesture_hint, iv_gesture_action_label(act, ui->zh));
    }
    int hx = ui->img_cursor.x + 12;
    int hy = ui->img_cursor.y - 26;
    if (hx + 96 > ui->width) hx = ui->img_cursor.x - 102;
    if (hy < 4) hy = ui->img_cursor.y + 12;
    lv_obj_set_pos(ui->img_gesture_hint, hx, hy);
    hide(ui->img_gesture_hint, false);
}

static void img_close_imu(ebook_ui_t *ui)
{
    if (ui->img_cal_dirty && ui->img_cal.valid && !ui->img_sensor.demo) {
        (void)epass_imu_cal_save(&ui->img_cal);
        ui->img_cal_dirty = false;
    }
    if (ui->img_imu_online) {
        imu_sensor_close(&ui->img_sensor);
        ui->img_imu_online = false;
    }
}

static void img_exit_cursor_mode(ebook_ui_t *ui)
{
    iv_gesture_cancel(&ui->img_gesture);
    img_hide_gesture_overlays(ui);
    ui->img_cursor_mode = false;
    epass_imu_cursor_set_enabled(&ui->img_cursor, false);
    epass_imu_cursor_lvgl_sync(&ui->img_cursor_ov, &ui->img_cursor);
    img_close_imu(ui);
    img_update_status(ui);
}

static void img_enter_cursor_mode(ebook_ui_t *ui)
{
    if (!ui->image_view_open || !ui->image_view_pixels)
        return;
    ui->img_cursor_mode = true;
    ui->img_next_imu_probe = 0;
    ui->img_prev_sample_ms = 0;
    epass_key_indicator_clear(&ui->indicator);
    if (ui->img_imu_online && ui->img_attitude.ready)
        attitude_recenter(&ui->img_attitude);
    (void)epass_imu_cal_load(&ui->img_cal);
    epass_imu_cursor_config_t cfg;
    epass_imu_cursor_default_config(&cfg, ui->width, ui->height);
    epass_imu_cursor_apply_speed(&cfg.range_deg, &cfg.smooth_min_alpha,
                                 &cfg.smooth_max_alpha, ui->img_cal.cursor_speed);
    epass_imu_cursor_init(&ui->img_cursor, &cfg);
    epass_imu_cursor_set_enabled(&ui->img_cursor, true);
    ui->img_cursor.visible = true;
    ui->img_cursor.state = IMU_CURSOR_ACTIVE;
    ui->img_cursor.last_move_ms = lv_tick_get();
    epass_imu_cursor_lvgl_sync(&ui->img_cursor_ov, &ui->img_cursor);
    img_update_status(ui);
}

static void img_free_buffer(ebook_ui_t *ui)
{
    if (ui->image_view_image)
        lv_image_set_src(ui->image_view_image, NULL);
    if (ui->image_view_pixels) {
        lv_image_cache_drop(&ui->image_view_dsc);
        free(ui->image_view_pixels);
        ui->image_view_pixels = NULL;
    }
    ui->image_view_pixel_count = 0;
    ui->img_w = ui->img_h = ui->img_orig_w = ui->img_orig_h = 0;
    ui->img_transform_valid = false;
}

static void img_hide_loading(ebook_ui_t *ui)
{
    hide(ui->placeholder, true);
    lv_obj_set_parent(ui->placeholder, ui->reader_root);
}

static void close_image_view(ebook_ui_t *ui)
{
    if (ui->image_pending && ui->image_view_open)
        img_hide_loading(ui);
    if (ui->img_cursor_mode || ui->img_imu_online)
        img_exit_cursor_mode(ui);
    ui->image_view_open = false;
    ui->img_enter_down = false;
    ui->img_enter_long_fired = false;
    hide(ui->img_minimap, true);
    img_hide_gesture_overlays(ui);
    epass_key_indicator_clear(&ui->indicator);
    img_free_buffer(ui);
    hide(ui->image_view_root, true);
    reset_input(ui);
}

static bool img_load_index(ebook_ui_t *ui, size_t index)
{
    if (!ui->engine || ui->page_pending || ui->image_pending || index >= ui->img_count)
        return false;
    if (ui->img_cursor_mode)
        img_exit_cursor_mode(ui);
    img_free_buffer(ui);
    hide(ui->img_status, true);
    hide(ui->img_minimap, true);
    ui->image_pending = true;
    ui->image_placeholder_painted = false;
    lv_obj_set_parent(ui->placeholder, ui->image_view_root);
    lv_obj_move_foreground(ui->placeholder);
    show_loading_placeholder(ui, tr(ui, "正在加载图片", "Loading image"));
    lv_label_set_text_fmt(ui->placeholder_hint, "%zu / %zu", index + 1, ui->img_count);

    pthread_mutex_lock(&ui->render_mu);
    ui->render_job_kind = 3;
    ui->render_engine = ui->engine;
    ui->image_job_index = index;
    ui->render_job_seq = ++ui->render_request_seq;
    ui->render_done = false;
    ui->render_has_job = true;
    pthread_cond_signal(&ui->render_cv);
    pthread_mutex_unlock(&ui->render_mu);
    return true;
}

static void poll_image(ebook_ui_t *ui)
{
    if (ui->image_view_open && !ui->image_placeholder_painted)
        return;
    pthread_mutex_lock(&ui->render_mu);
    if (!ui->render_done || ui->render_job_kind != 3 ||
        ui->render_done_seq != ui->render_request_seq) {
        pthread_mutex_unlock(&ui->render_mu);
        return;
    }
    ui->render_done = false;
    uint16_t *pixels = ui->image_done_pixels;
    ui->image_done_pixels = NULL;
    int w = ui->image_done_w, h = ui->image_done_h;
    int orig_w = ui->image_done_orig_w, orig_h = ui->image_done_orig_h;
    size_t index = ui->image_job_index;
    ebook_result_t result = ui->render_done_result;
    pthread_mutex_unlock(&ui->render_mu);

    ui->image_pending = false;
    if (!ui->image_view_open) {
        free(pixels);
        return;
    }
    img_hide_loading(ui);
    if (result != EBOOK_OK || !pixels || w <= 0 || h <= 0) {
        free(pixels);
        close_image_view(ui);
        toast_show(ui, tr(ui, "无法显示这张图片", "Cannot show this image"));
        lv_obj_move_foreground(ui->reader_toast);
        return;
    }
    ui->image_view_pixels = pixels;
    ui->image_view_pixel_count = (size_t)w * (size_t)h;
    ui->img_w = w;
    ui->img_h = h;
    ui->img_orig_w = orig_w > 0 ? orig_w : w;
    ui->img_orig_h = orig_h > 0 ? orig_h : h;
    ui->img_index = index;

    memset(&ui->image_view_dsc, 0, sizeof ui->image_view_dsc);
    ui->image_view_dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    ui->image_view_dsc.header.cf = LV_COLOR_FORMAT_RGB565;
    ui->image_view_dsc.header.w = (uint32_t)w;
    ui->image_view_dsc.header.h = (uint32_t)h;
    ui->image_view_dsc.header.stride = (uint32_t)w * 2u;
    ui->image_view_dsc.data_size = (uint32_t)((size_t)w * (size_t)h * 2u);
    ui->image_view_dsc.data = (const uint8_t *)pixels;

    lv_obj_set_size(ui->image_view_image, w, h);
    lv_image_set_src(ui->image_view_image, &ui->image_view_dsc);
    iv_view_init(&ui->img_view, ui->width, ui->height);
    iv_view_set_image_ex(&ui->img_view, ui->img_orig_w, ui->img_orig_h, ui->img_w, ui->img_h);
    iv_gesture_cancel(&ui->img_gesture);
    img_hide_gesture_overlays(ui);
    img_apply_transform(ui);
    img_update_status(ui);
    if (ui->img_status) {
        hide(ui->img_status, !ui->img_status_visible);
        lv_obj_move_foreground(ui->img_status);
    }
}

static void open_image_viewer(ebook_ui_t *ui, size_t index)
{
    if (!ui->engine || ui->page_pending || ui->image_pending)
        return;
    ui->img_count = ebook_engine_page_image_count(ui->engine);
    if (!ui->img_count || index >= ui->img_count)
        return;
    ui->image_view_open = true;
    ui->img_status_visible = true;
    nav_close(ui);
    hide(ui->image_view_root, false);
    lv_obj_move_foreground(ui->image_view_root);
    if (!img_load_index(ui, index))
        close_image_view(ui);
}

static void img_open_menu(ebook_ui_t *ui)
{
    const char *items[6];
    ui->img_menu_actions[0] = EIMG_ACT_CURSOR;
    items[0] = tr(ui, "光标模式", "Cursor mode");
    ui->img_menu_actions[1] = EIMG_ACT_FIT;
    items[1] = tr(ui, "适应屏幕", "Fit screen");
    ui->img_menu_actions[2] = EIMG_ACT_1TO1;
    items[2] = "1:1 / Fit";
    ui->img_menu_actions[3] = EIMG_ACT_ROTATE;
    items[3] = tr(ui, "旋转 90°", "Rotate 90°");
    ui->img_menu_actions[4] = EIMG_ACT_STATUS;
    items[4] = ui->img_status_visible ? tr(ui, "隐藏状态栏", "Hide status")
                                      : tr(ui, "显示状态栏", "Show status");
    ui->img_menu_actions[5] = EIMG_ACT_NONE;
    items[5] = tr(ui, "返回", "Back");
    epass_key_indicator_clear(&ui->indicator);
    char title[48];
    if (ui->img_count > 1)
        snprintf(title, sizeof title, tr(ui, "图片 %zu/%zu", "Image %zu/%zu"),
                 ui->img_index + 1, ui->img_count);
    else
        snprintf(title, sizeof title, "%s", tr(ui, "图片查看", "Image viewer"));
    epass_popup_menu_open(&ui->popup, title, NULL, items, 6, 0, 0, POPUP_IMAGE_MENU);
}

static void img_handle_popup_result(ebook_ui_t *ui, int index)
{
    if (index < 0 || index >= 6)
        return;
    switch (ui->img_menu_actions[index]) {
    case EIMG_ACT_CURSOR:
        img_enter_cursor_mode(ui);
        break;
    case EIMG_ACT_FIT:
        iv_view_fit(&ui->img_view);
        img_apply_transform(ui);
        break;
    case EIMG_ACT_1TO1:
        iv_view_toggle_1to1(&ui->img_view, ui->width * 0.5f, ui->height * 0.5f);
        img_apply_transform(ui);
        break;
    case EIMG_ACT_ROTATE:
        iv_view_rotate_cw(&ui->img_view);
        img_apply_transform(ui);
        break;
    case EIMG_ACT_STATUS:
        ui->img_status_visible = !ui->img_status_visible;
        hide(ui->img_status, !ui->img_status_visible);
        img_update_minimap(ui);
        break;
    default:
        break;
    }
}

static void img_apply_gesture_action(ebook_ui_t *ui, const iv_gesture_result_t *r)
{
    switch (r->action) {
    case IV_ACT_BOX_ZOOM:
        if (iv_view_zoom_box(&ui->img_view, r->x0, r->y0, r->x1, r->y1))
            img_apply_transform(ui);
        break;
    case IV_ACT_FIT:
        iv_view_fit(&ui->img_view);
        img_apply_transform(ui);
        break;
    case IV_ACT_ZOOM_IN:
        iv_view_zoom_at(&ui->img_view, 1.5f, (float)r->x0, (float)r->y0);
        img_apply_transform(ui);
        break;
    case IV_ACT_ZOOM_OUT:
        iv_view_zoom_at(&ui->img_view, 1.0f / 1.5f, (float)r->x0, (float)r->y0);
        img_apply_transform(ui);
        break;
    case IV_ACT_PREV_IMG:
        if (ui->img_count > 1) {
            size_t next = ui->img_index > 0 ? ui->img_index - 1 : ui->img_count - 1;
            (void)img_load_index(ui, next);
        }
        break;
    case IV_ACT_NEXT_IMG:
        if (ui->img_count > 1) {
            size_t next = (ui->img_index + 1) % ui->img_count;
            (void)img_load_index(ui, next);
        }
        break;
    case IV_ACT_ROTATE_CW:
        iv_view_rotate_cw(&ui->img_view);
        img_apply_transform(ui);
        break;
    case IV_ACT_TOGGLE_1TO1:
        iv_view_toggle_1to1(&ui->img_view, (float)r->x0, (float)r->y0);
        img_apply_transform(ui);
        break;
    case IV_ACT_PAN:
    case IV_ACT_NONE:
    default:
        break;
    }
}

static void img_handle_key(ebook_ui_t *ui, const hal_input_event_t *event)
{
    if (ui->img_cursor_mode) {
        if (event->repeat)
            return;
        if (event->key == HAL_KEY_4 && event->pressed) {
            img_exit_cursor_mode(ui);
            return;
        }
        iv_drag_kind_t kind = event->key == HAL_KEY_1 ? IV_DRAG_ZOOM
                            : event->key == HAL_KEY_2 ? IV_DRAG_QUICK
                            : event->key == HAL_KEY_3 ? IV_DRAG_PAN
                            : IV_DRAG_NONE;
        if (kind == IV_DRAG_NONE)
            return;
        if (event->pressed) {
            if (ui->img_gesture.drag != IV_DRAG_NONE || ui->img_key3_tap_only)
                return;
            if (kind == IV_DRAG_PAN && !iv_view_can_pan(&ui->img_view)) {
                ui->img_key3_tap_only = true;
                return;
            }
            ui->img_key3_tap_only = false;
            iv_gesture_begin(&ui->img_gesture, kind, ui->img_cursor.x, ui->img_cursor.y);
            if (kind == IV_DRAG_PAN) {
                ui->img_cursor.state = IMU_CURSOR_KEY_HOLD;
                ui->img_cursor.visible = true;
            }
            img_place_anchor(ui);
            img_sync_gesture_overlays(ui);
            epass_imu_cursor_lvgl_sync(&ui->img_cursor_ov, &ui->img_cursor);
        } else if (kind == IV_DRAG_PAN && ui->img_key3_tap_only) {
            ui->img_key3_tap_only = false;
            ui->img_status_visible = !ui->img_status_visible;
            hide(ui->img_status, !ui->img_status_visible);
            img_update_minimap(ui);
        } else if (ui->img_gesture.drag == kind) {
            bool did_pan = (kind == IV_DRAG_PAN && ui->img_gesture.pan_moved);
            iv_gesture_result_t r = iv_gesture_end(&ui->img_gesture,
                                                   ui->img_cursor.x, ui->img_cursor.y);
            if (kind == IV_DRAG_PAN) {
                ui->img_cursor.state = IMU_CURSOR_ACTIVE;
                if (did_pan) {
                    img_apply_transform(ui);
                } else {
                    /* Deadzone KEY3 tap toggles status bar + mini-map together. */
                    ui->img_status_visible = !ui->img_status_visible;
                    hide(ui->img_status, !ui->img_status_visible);
                    img_update_minimap(ui);
                }
            }
            img_hide_gesture_overlays(ui);
            epass_imu_cursor_lvgl_sync(&ui->img_cursor_ov, &ui->img_cursor);
            if (kind != IV_DRAG_PAN)
                img_apply_gesture_action(ui, &r);
        }
        return;
    }

    if (event->repeat)
        return;
    const char *short_act = event->key == HAL_KEY_1 ? tr(ui, "上一张", "Prev")
                          : event->key == HAL_KEY_2 ? tr(ui, "下一张", "Next")
                          : event->key == HAL_KEY_3 ? tr(ui, "光标模式", "Cursor")
                          : tr(ui, "返回", "Back");
    const char *hold_act = event->key == HAL_KEY_3 ? tr(ui, "菜单", "Menu") : NULL;
    if (ui->zh)
        epass_key_indicator_event(&ui->indicator, event, short_act, hold_act, EPASS_KEY_HOLD_MS);

    if (event->key == HAL_KEY_1 && event->pressed) {
        if (ui->img_count > 1) {
            size_t next = ui->img_index > 0 ? ui->img_index - 1 : ui->img_count - 1;
            (void)img_load_index(ui, next);
        }
    } else if (event->key == HAL_KEY_2 && event->pressed) {
        if (ui->img_count > 1) {
            size_t next = (ui->img_index + 1) % ui->img_count;
            (void)img_load_index(ui, next);
        }
    } else if (event->key == HAL_KEY_3) {
        if (event->pressed) {
            ui->img_enter_down = true;
            ui->img_enter_long_fired = false;
            ui->img_enter_down_at = lv_tick_get();
        } else if (ui->img_enter_down) {
            bool was_long = ui->img_enter_long_fired;
            ui->img_enter_down = false;
            if (!was_long)
                img_enter_cursor_mode(ui);
        }
    } else if (event->key == HAL_KEY_4 && event->pressed) {
        close_image_view(ui);
    }
}

static void img_tick(ebook_ui_t *ui, uint32_t now_ms)
{
    if (ui->img_enter_down && !ui->img_enter_long_fired &&
        (int32_t)(now_ms - ui->img_enter_down_at) >= (int32_t)EPASS_KEY_HOLD_MS) {
        ui->img_enter_long_fired = true;
        ui->img_enter_down = false;
        img_open_menu(ui);
        return;
    }
    if (!ui->img_cursor_mode)
        return;
    if (!ui->img_imu_online) {
        if ((int32_t)(now_ms - ui->img_next_imu_probe) >= 0) {
            ui->img_next_imu_probe = now_ms + 1500u;
            if (imu_sensor_open(&ui->img_sensor)) {
                ui->img_imu_online = true;
                (void)epass_imu_cal_load(&ui->img_cal);
                epass_imu_cursor_apply_speed(&ui->img_cursor.cfg.range_deg,
                                             &ui->img_cursor.cfg.smooth_min_alpha,
                                             &ui->img_cursor.cfg.smooth_max_alpha,
                                             ui->img_cal.cursor_speed);
                vec3_t a = {0, 0, 9.80665f}, g = {0};
                (void)imu_sensor_read(&ui->img_sensor, &a, &g);
                attitude_init_with_bias(&ui->img_attitude, ui->img_cal.gyro_bias,
                                        sensor_to_board(a));
                ui->img_prev_sample_ms = 0;
                img_update_status(ui);
            }
        }
        return;
    }

    vec3_t raw_a, raw_g;
    if (!imu_sensor_read(&ui->img_sensor, &raw_a, &raw_g)) {
        imu_sensor_close(&ui->img_sensor);
        ui->img_imu_online = false;
        ui->img_next_imu_probe = now_ms + 1500u;
        img_update_status(ui);
        return;
    }
    float dt = ui->img_prev_sample_ms
                   ? (float)(now_ms - ui->img_prev_sample_ms) / 1000.0f : 0.016f;
    ui->img_prev_sample_ms = now_ms;
    vec3_t ba = sensor_to_board(raw_a);
    vec3_t bg = sensor_to_board(raw_g);
    attitude_update(&ui->img_attitude, ba, bg, dt);
    if (!ui->img_sensor.demo && attitude_track_bias(&ui->img_attitude, ba, bg, dt)) {
        ui->img_cal.gyro_bias = ui->img_attitude.bias;
        ui->img_cal.valid = true;
        ui->img_cal_dirty = true;
    }

    /* Option A: Lie-algebra quaternion delta in the reference screen's own axes
     * (initial-pose independent, ignores in-plane twist delta.z). */
    vec3_t ctilt = attitude_relative_cursor_deg(&ui->img_attitude);
    epass_imu_cursor_apply_direction(&ctilt, ui->img_cal.cursor_invert);
    float gyro_dps = sqrtf(bg.x * bg.x + bg.y * bg.y + bg.z * bg.z) * 57.29577951f;
    bool changed = epass_imu_cursor_update(&ui->img_cursor, ctilt.x, ctilt.y,
                                           gyro_dps, dt, now_ms);
    if (changed) {
        if (ui->img_gesture.drag != IV_DRAG_NONE) {
            iv_gesture_result_t r = iv_gesture_move(&ui->img_gesture,
                                                    ui->img_cursor.x, ui->img_cursor.y);
            if (r.action == IV_ACT_PAN && (r.pan_dx || r.pan_dy) &&
                iv_view_can_pan(&ui->img_view)) {
                /* Accumulate pan offset during drag and commit image render once on release. */
                iv_view_pan(&ui->img_view, (float)r.pan_dx, (float)r.pan_dy);
            }
            img_sync_gesture_overlays(ui);
        }
        epass_imu_cursor_lvgl_sync(&ui->img_cursor_ov, &ui->img_cursor);
    }
}

static void img_build_overlays(ebook_ui_t *ui)
{
    int w = ui->width;
    int h = ui->height;
    iv_view_init(&ui->img_view, w, h);
    iv_gesture_init(&ui->img_gesture);
    epass_imu_cursor_config_t cfg;
    epass_imu_cursor_default_config(&cfg, w, h);
    epass_imu_cursor_init(&ui->img_cursor, &cfg);
    ui->img_shown_hint_action = -1;

    ui->img_status = lv_label_create(ui->image_view_root);
    lv_obj_set_width(ui->img_status, w);
    lv_obj_align(ui->img_status, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_pad_all(ui->img_status, epass_sx(w, 6), 0);
    lv_obj_set_style_text_font(ui->img_status, ui->small, 0);
    lv_obj_set_style_bg_color(ui->img_status, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(ui->img_status, LV_OPA_70, 0);
    lv_obj_set_style_text_color(ui->img_status, lv_color_white(), 0);
    lv_label_set_long_mode(ui->img_status, LV_LABEL_LONG_DOT);

    ui->img_minimap = lv_obj_create(ui->image_view_root);
    lv_obj_remove_style_all(ui->img_minimap);
    lv_obj_set_style_bg_color(ui->img_minimap, lv_color_hex(EPASS_COL_HEADER), 0);
    lv_obj_set_style_bg_opa(ui->img_minimap, LV_OPA_60, 0);
    lv_obj_set_style_border_width(ui->img_minimap, 1, 0);
    lv_obj_set_style_border_color(ui->img_minimap, lv_color_hex(EPASS_COL_CARD_BORDER), 0);
    lv_obj_remove_flag(ui->img_minimap, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    ui->img_minimap_rect = lv_obj_create(ui->img_minimap);
    lv_obj_remove_style_all(ui->img_minimap_rect);
    lv_obj_set_style_bg_color(ui->img_minimap_rect, lv_color_hex(EPASS_COL_ACCENT), 0);
    lv_obj_set_style_bg_opa(ui->img_minimap_rect, LV_OPA_20, 0);
    lv_obj_set_style_border_width(ui->img_minimap_rect, 1, 0);
    lv_obj_set_style_border_color(ui->img_minimap_rect, lv_color_hex(EPASS_COL_ACCENT), 0);
    lv_obj_remove_flag(ui->img_minimap_rect, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    hide(ui->img_minimap, true);

    ui->img_anchor_h = epass_panel(lv_layer_top(), 0, 0, w, 1, 0, EPASS_COL_WARN);
    lv_obj_set_style_bg_opa(ui->img_anchor_h, LV_OPA_70, 0);
    ui->img_anchor_v = epass_panel(lv_layer_top(), 0, 0, 1, h, 0, EPASS_COL_WARN);
    lv_obj_set_style_bg_opa(ui->img_anchor_v, LV_OPA_70, 0);
    ui->img_anchor_dot = epass_panel(lv_layer_top(), 0, 0, 7, 7, 3, EPASS_COL_WARN);
    ui->img_drag_line = lv_line_create(lv_layer_top());
    lv_obj_set_style_line_color(ui->img_drag_line, lv_color_hex(EPASS_COL_WARN), 0);
    lv_obj_set_style_line_width(ui->img_drag_line, 2, 0);
    lv_obj_set_style_line_opa(ui->img_drag_line, LV_OPA_90, 0);
    lv_obj_set_style_line_rounded(ui->img_drag_line, true, 0);
    lv_obj_remove_flag(ui->img_drag_line, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    ui->img_zoom_box = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(ui->img_zoom_box);
    lv_obj_set_style_bg_color(ui->img_zoom_box, lv_color_hex(EPASS_COL_ACCENT), 0);
    lv_obj_set_style_bg_opa(ui->img_zoom_box, LV_OPA_20, 0);
    lv_obj_set_style_border_width(ui->img_zoom_box, 2, 0);
    lv_obj_set_style_border_color(ui->img_zoom_box, lv_color_hex(EPASS_COL_ACCENT), 0);
    lv_obj_remove_flag(ui->img_zoom_box, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    ui->img_gesture_hint = lv_label_create(lv_layer_top());
    lv_obj_set_style_text_font(ui->img_gesture_hint, ui->small, 0);
    lv_obj_set_style_text_color(ui->img_gesture_hint, lv_color_hex(EPASS_COL_TEXT), 0);
    lv_obj_set_style_bg_color(ui->img_gesture_hint, lv_color_hex(EPASS_COL_HEADER), 0);
    lv_obj_set_style_bg_opa(ui->img_gesture_hint, LV_OPA_90, 0);
    lv_obj_set_style_pad_hor(ui->img_gesture_hint, 6, 0);
    lv_obj_set_style_pad_ver(ui->img_gesture_hint, 3, 0);
    lv_obj_set_style_radius(ui->img_gesture_hint, 4, 0);
    img_hide_gesture_overlays(ui);

    epass_imu_cursor_lvgl_init(&ui->img_cursor_ov);
}
