/* ---------- bookmarks / TOC / details / progress ---------- */

static void show_bookmark_added_feedback(ebook_ui_t *ui, ebook_bookmark_add_result_t result)
{
    if (result == EBOOK_BOOKMARK_ADDED)
        toast_show(ui, tr(ui, "已添加书签", "Bookmark added"));
    else if (result == EBOOK_BOOKMARK_DUPLICATE)
        toast_show(ui, tr(ui, "本页已有书签", "This page already has a bookmark"));
    else if (result == EBOOK_BOOKMARK_FULL)
        toast_show(ui, tr(ui, "书签已满，请先删除", "Bookmark list is full"));
    else
        toast_show(ui, tr(ui, "无法添加书签", "Cannot add bookmark"));
}

static void add_bookmark(ebook_ui_t *ui)
{
    if (!ui->engine || ui->page_pending)
        return;
    char location[EBOOK_LOCATION_MAX], label[EBOOK_BOOKMARK_LABEL_MAX];
    if (ebook_engine_get_location(ui->engine, location, sizeof location) != EBOOK_OK ||
        !location[0]) {
        toast_show(ui, tr(ui, "无法获取阅读位置", "Cannot get reading position"));
        return;
    }
    if (ebook_engine_describe_current(ui->engine, label, sizeof label) != EBOOK_OK ||
        !label[0])
        snprintf(label, sizeof label, "%s", tr(ui, "当前页", "Current page"));
    ebook_bookmark_add_result_t result = ebook_bookmark_add(&ui->progress, location, label);
    show_bookmark_added_feedback(ui, result);
    if (result == EBOOK_BOOKMARK_ADDED && !save_reader_progress(ui))
        toast_show(ui, tr(ui, "书签已添加，但保存失败", "Bookmark added, but saving failed"));
}

static void open_toc(ebook_ui_t *ui)
{
    if (!ui->engine)
        return;
    if (!ebook_engine_toc_count(ui->engine)) {
        toast_show(ui, tr(ui, "本书暂无目录", "This book has no contents"));
        return;
    }
    ui->selected = 0;
    (void)save_reader_progress(ui);
    enter_picker(ui, VIEW_TOC);
}

static void open_bookmarks(ebook_ui_t *ui)
{
    if (ui->progress.bookmark_count <= 0) {
        toast_show(ui, tr(ui, "暂无书签", "No bookmarks"));
        return;
    }
    ui->selected = 0;
    (void)save_reader_progress(ui);
    enter_picker(ui, VIEW_BOOKMARKS);
}

static void copy_details_text(ebook_ui_t *ui, char *out, size_t capacity)
{
    const ebook_metadata_t *meta = ebook_engine_metadata(ui->engine);
    char title[EBOOK_ENGINE_TITLE_MAX] = "", author[EBOOK_ENGINE_AUTHOR_MAX] = "";
    if (meta) {
        snprintf(title, sizeof title, "%s", meta->title);
        snprintf(author, sizeof author, "%s", meta->author);
    }
    if (!title[0]) {
        display_name(strrchr(ui->reader_path, '/') ? strrchr(ui->reader_path, '/') + 1
                                                   : ui->reader_path,
                     title, sizeof title);
    }
    if (!author[0])
        snprintf(author, sizeof author, "%s", tr(ui, "未知作者", "Unknown author"));
    const char *format = meta && meta->format[0] ? meta->format
                                                  : format_from_name(ui->reader_path);
    const char *language = meta && meta->language[0] ? meta->language : "—";
    size_t pages = ebook_engine_page_count(ui->engine);
    size_t page = ebook_engine_current_page(ui->engine);
    unsigned percent = reader_percent(page, pages);
    double megabytes = (double)(meta ? meta->file_size : (uint64_t)ui->book_id.bytes) / 1048576.0;
    snprintf(out, capacity,
             tr(ui,
                "书名：%s\n作者：%s\n格式：%s\n语言：%s\n文件大小：%.1f MB\n页数：%zu 页（当前排版）\n阅读进度：%u%% · 第 %zu / %zu 页\n目录：%zu 项\n书签：%d 条\n位置：%s",
                "Title: %s\nAuthor: %s\nFormat: %s\nLanguage: %s\nSize: %.1f MB\nPages: %zu (current layout)\nProgress: %u%% · page %zu / %zu\nContents: %zu items\nBookmarks: %d\nPath: %s"),
             title, author, format, language, megabytes, pages,
             percent, page + 1, pages, ebook_engine_toc_count(ui->engine),
             ui->progress.bookmark_count, ui->reader_path);
}

static void open_details(ebook_ui_t *ui)
{
    if (!ui->engine)
        return;
    char text[1536];
    copy_details_text(ui, text, sizeof text);
    epass_details_open(&ui->details, tr(ui, "书籍详情", "Book details"), text);
}

static void open_jump_prompt(ebook_ui_t *ui)
{
    if (!ui->engine || ui->page_pending || !ui->reader_pages || ui->reader_pages > INT_MAX)
        return;
    epass_editor_begin(&ui->editor, 0, (int)ui->reader_pages - 1, (int)ui->reader_current,
                       EPASS_EDIT_ACCELERATE);
    ui->prompt_kind = PROMPT_JUMP;
    lv_label_set_text(ui->prompt_title, tr(ui, "跳转进度", "Go to page"));
    char value[80];
    snprintf(value, sizeof value, tr(ui, "<  第 %d / %zu 页 · %u%%  >",
                                    "<  Page %d / %zu · %u%%  >"),
             ui->editor.value + 1, ui->reader_pages,
             reader_percent((size_t)ui->editor.value, ui->reader_pages));
    lv_label_set_text(ui->prompt_value, value);
    lv_label_set_text(ui->prompt_desc, tr(ui, "按住 1 / 2 快进或快退；点按逐页", "Hold 1 / 2 to move faster; tap for one page"));
    lv_obj_remove_flag(ui->prompt, LV_OBJ_FLAG_HIDDEN);
    lv_obj_update_layout(ui->prompt);
    lv_obj_center(ui->prompt);
    lv_obj_move_foreground(ui->prompt);
}

static void refresh_prompt(ebook_ui_t *ui)
{
    if (ui->prompt_kind == PROMPT_NONE)
        return;
    char value[80], desc[160];
    if (ui->prompt_kind == PROMPT_SETTING) {
        setting_value(ui, ui->editing_option, ui->editor.value, value, sizeof value);
        char shown[96];
        snprintf(shown, sizeof shown, "<  %s  >", value);
        lv_label_set_text(ui->prompt_value, shown);
        lv_label_set_text(ui->prompt_desc, setting_help(ui, ui->editing_option));
    } else if (ui->prompt_kind == PROMPT_RESUME) {
        lv_label_set_text(ui->prompt_value, ui->editor.value
                                               ? tr(ui, "<  继续阅读  >", "<  Resume  >")
                                               : tr(ui, "<  从头开始  >", "<  Start over  >"));
        snprintf(desc, sizeof desc, tr(ui, "上次读到 %u%% · 第 %u / %u 页",
                                       "Last at %u%% · page %u / %u"),
                 ui->pending_percent, ui->pending_page + 1, ui->pending_pages);
        lv_label_set_text(ui->prompt_desc, desc);
    } else if (ui->prompt_kind == PROMPT_JUMP) {
        snprintf(value, sizeof value, tr(ui, "<  第 %d / %zu 页 · %u%%  >",
                                        "<  Page %d / %zu · %u%%  >"),
                 ui->editor.value + 1, ui->reader_pages,
                 reader_percent((size_t)ui->editor.value, ui->reader_pages));
        lv_label_set_text(ui->prompt_value, value);
        lv_label_set_text(ui->prompt_desc,
                          tr(ui, "按住 1 / 2 快进或快退；点按逐页",
                             "Hold 1 / 2 to move faster; tap for one page"));
    }
    lv_obj_update_layout(ui->prompt);
    lv_obj_center(ui->prompt);
}

static void hide_prompt(ebook_ui_t *ui)
{
    if (ui->prompt)
        lv_obj_add_flag(ui->prompt, LV_OBJ_FLAG_HIDDEN);
    ui->prompt_kind = PROMPT_NONE;
    ui->editing_option = -1;
}

static void open_setting_editor(ebook_ui_t *ui)
{
    int option = (int)ui->selected, min = 0, max = 0;
    if (option < 0 || option >= SET_COUNT)
        return;
    switch (option) {
    case SET_FONT: max = EBOOK_FONT_CHOICE_COUNT - 1; break;
    case SET_THEME: max = EBOOK_THEME_EYE; break;
    case SET_BRIGHTNESS: min = 1; max = 9; break;
    case SET_RESUME: max = EBOOK_RESUME_NEVER; break;
    default: return;
    }
    epass_editor_begin(&ui->editor, min, max, setting_current(ui, option), EPASS_EDIT_CHOICE);
    ui->prompt_kind = PROMPT_SETTING;
    ui->editing_option = option;
    lv_label_set_text(ui->prompt_title, setting_name(ui, option));
    refresh_prompt(ui);
    lv_obj_remove_flag(ui->prompt, LV_OBJ_FLAG_HIDDEN);
    lv_obj_update_layout(ui->prompt);
    lv_obj_center(ui->prompt);
    lv_obj_move_foreground(ui->prompt);
}

static bool request_reader_style(ebook_ui_t *ui, const ebook_style_t *old_style)
{
    if (!ui->engine || ui->page_pending || !old_style)
        return false;
    char location[EBOOK_LOCATION_MAX] = "";
    bool have_location = ebook_engine_get_location(ui->engine, location, sizeof location) == EBOOK_OK &&
                         location[0];
    size_t old_page = ebook_engine_current_page(ui->engine);
    ebook_style_t style = make_style(ui);
    ui->render_request_seq++;
    if (!ui->render_request_seq)
        ui->render_request_seq = 1;
    ui->page_pending = true;
    ui->page_failed = false;
    ui->loading_dots = 0;
    ui->loading_dots_at = lv_tick_get();
    ui->shown_progress = UINT_MAX;
    atomic_store_explicit(&ui->render_progress, 0, memory_order_relaxed);
    style_loading_placeholder(ui);
    lv_label_set_text(ui->placeholder_label, tr(ui, "正在应用版式", "Applying layout"));
    lv_label_set_text_fmt(ui->placeholder_hint,
                          tr(ui, "第 %zu / %zu 页 · 请稍候", "Page %zu / %zu · please wait"),
                          ui->reader_current + 1, ui->reader_pages);
    hide(ui->placeholder_bar, true);
    hide(ui->reader_image, true);
    hide(ui->placeholder, false);
    update_reader_chrome(ui);
    ui->render_style = style;
    ui->render_rollback_style = *old_style;
    snprintf(ui->render_style_location, sizeof ui->render_style_location, "%s", location);
    ui->render_style_old_page = old_page;
    ui->render_style_have_location = have_location;
    ui->style_done_ok = false;
    ui->style_rollback_ok = false;
    style_request(ui, ui->render_request_seq);
    return true;
}

static void commit_setting(ebook_ui_t *ui, int option, int value)
{
    ebook_prefs_t draft = ui->prefs;
    switch (option) {
    case SET_FONT: draft.font_index = (uint8_t)value; break;
    case SET_THEME: draft.theme = (uint8_t)value; break;
    case SET_BRIGHTNESS: draft.brightness = (uint8_t)value; break;
    case SET_RESUME: draft.resume = (uint8_t)value; break;
    default: return;
    }
    bool style_changed = draft.font_index != ui->prefs.font_index ||
                         draft.theme != ui->prefs.theme;
    if (style_changed && ui->engine && ui->page_pending) {
        lv_label_set_text(ui->picker.status,
                          tr(ui, "正在应用版式，请稍候", "Applying layout, please wait"));
        return;
    }
    ebook_style_t old_style = {0};
    if (style_changed && ui->engine)
        old_style = make_style(ui);
    if (!ebook_prefs_save(&draft)) {
        lv_label_set_text(ui->picker.status, tr(ui, "无法保存设置", "Cannot save settings"));
        return;
    }
    ui->prefs = draft;
    ebook_platform_set_brightness(ui->prefs.brightness);
    bool style_ok = true;
    if (ui->engine && style_changed)
        style_ok = request_reader_style(ui, &old_style);
    refresh_picker(ui);
    if (!style_ok)
        lv_label_set_text(ui->picker.status,
                          tr(ui, "设置已保存，但版式应用失败", "Settings saved, but layout failed"));
}

static void bookmark_jump(ebook_ui_t *ui, size_t index)
{
    if (!ui->engine || index >= (size_t)ui->progress.bookmark_count) {
        lv_label_set_text(ui->picker.status, tr(ui, "书签位置已失效", "Bookmark is no longer valid"));
        return;
    }
    const char *location = ui->progress.bookmarks[index].location;
    if (ebook_engine_go_to_location(ui->engine, location, NULL) != EBOOK_OK) {
        lv_label_set_text(ui->picker.status, tr(ui, "书签位置已失效", "Bookmark is no longer valid"));
        return;
    }
    size_t page = ebook_engine_current_page(ui->engine);
    reader_request_page(ui, page);
    show_reader(ui);
}

static void confirm_delete_bookmark(ebook_ui_t *ui)
{
    if (ui->selected >= (size_t)ui->progress.bookmark_count)
        return;
    epass_confirm_open(&ui->confirm, tr(ui, "删除这条书签？", "Delete this bookmark?"),
                       ui->progress.bookmarks[ui->selected].label,
                       tr(ui, "取消", "Cancel"), tr(ui, "删除", "Delete"), true, 0,
                       CONFIRM_DELETE_BOOKMARK);
}

static void open_book_list_popup(ebook_ui_t *ui)
{
    size_t count = picker_count(ui);
    if (!count || ui->selected >= count)
        return;
    const char *items[] = {tr(ui, "阅读", "Read"), tr(ui, "从头阅读", "Start over"),
                           tr(ui, "返回", "Back")};
    char title[EBOOK_NAME_MAX], base[EBOOK_NAME_MAX], shown[EBOOK_NAME_MAX];
    const char *name = ui->view == VIEW_RECENT ? ui->recent.items[ui->selected].name
                                               : ui->browse_model.files.names[ui->selected];
    epass_browse_display_name(name, base, sizeof base);
    display_name(base, shown, sizeof shown);
    snprintf(title, sizeof title, "%s", shown);
    epass_popup_menu_open(&ui->popup, title, tr(ui, "选择操作", "Choose an action"),
                          items, 3, 0, 0, POPUP_BOOK_LIST);
}

static void open_directory_details(ebook_ui_t *ui)
{
    if (ui->selected >= ui->browse_model.files.count || !ebook_row_is_dir(ui, ui->selected))
        return;
    char rel[PATH_MAX], shown[EBOOK_NAME_MAX];
    snprintf(rel, sizeof rel, "%s", ui->browse_model.files.names[ui->selected]);
    size_t len = strlen(rel);
    if (len && rel[len - 1] == '/')
        rel[len - 1] = 0;
    epass_browse_display_name(rel, shown, sizeof shown);
    size_t children = epass_browse_model_child_count(&ui->browse_model, ui->selected);
    char text[1024];
    snprintf(text, sizeof text,
             tr(ui, "名称：%s\n位置：%s/%s\n项目：%zu 项",
                "Name: %s\nLocation: %s/%s\nItems: %zu"),
             shown, EBOOK_DIR, rel, children);
    epass_details_open(&ui->details, tr(ui, "目录详情", "Folder details"), text);
}

static void open_bookmark_popup(ebook_ui_t *ui)
{
    if (ui->selected >= (size_t)ui->progress.bookmark_count)
        return;
    const char *items[] = {tr(ui, "跳转", "Go to"), tr(ui, "删除书签", "Delete bookmark"),
                           tr(ui, "返回", "Back")};
    epass_popup_menu_open(&ui->popup, ui->progress.bookmarks[ui->selected].label, NULL,
                          items, 3, 0, 1 << 1, POPUP_BOOKMARKS);
}

static void nav_set_focus(ebook_ui_t *ui)
{
    for (int i = 0; i < NAV_BTN_COUNT; ++i)
        lv_obj_set_style_bg_color(ui->nav_buttons[i],
                                  lv_color_hex(i == (int)ui->nav_focus ? EPASS_COL_BTN_FOCUS
                                                                      : EPASS_COL_BTN),
                                  0);
}

static void nav_refresh_actual(ebook_ui_t *ui)
{
    if (!ui->nav_root)
        return;
    char page_text[64], pct_text[24];
    snprintf(page_text, sizeof page_text, tr(ui, "第 %zu / %zu 页", "Page %zu / %zu"),
             ui->reader_current + 1, ui->reader_pages);
    lv_label_set_text(ui->nav_current_page, page_text);
    unsigned percent = reader_percent(ui->reader_current, ui->reader_pages);
    snprintf(pct_text, sizeof pct_text, "%u%%", percent);
    lv_label_set_text(ui->nav_current_pct, pct_text);
    lv_bar_set_value(ui->nav_bar, (int32_t)percent, LV_ANIM_OFF);
}

static void nav_hide_cursor(ebook_ui_t *ui)
{
    ui->nav_cursor_valid = false;
    hide(ui->nav_cursor_page, true);
    uint32_t duration = ui->reader_pages > 1 ? (uint32_t)(ui->reader_pages - 1) : 0;
    epass_timeline_update(&ui->nav_timeline, duration, 0, false, false, false, 0, 0);
}

static void nav_update_cursor(ebook_ui_t *ui, uint32_t now)
{
    if (ui->nav_mode != NAV_PROGRESS_EDIT)
        return;
    uint32_t duration = ui->reader_pages > 1 ? (uint32_t)(ui->reader_pages - 1) : 0;
    uint32_t preview = (uint32_t)ui->nav_preview_page;
    epass_timeline_update(&ui->nav_timeline, duration, preview, true,
                          ((now / 450u) & 1u) != 0u, false, 0, 0);
    if (ui->nav_cursor_valid && ui->nav_cursor_last_page == ui->nav_preview_page)
        return;
    ui->nav_cursor_valid = true;
    ui->nav_cursor_last_page = ui->nav_preview_page;
    char number[24];
    snprintf(number, sizeof number, "%zu", ui->nav_preview_page + 1);
    lv_label_set_text(ui->nav_cursor_page, number);
    lv_area_t area = {
        epass_sx(ui->width, 14),
        0,
        epass_sx(ui->width, 14) + epass_sx(ui->width, 332) - 1,
        0
    };
    int32_t x = epass_timeline_x(&area, preview, duration);
    int32_t width = epass_sx(ui->width, 60);
    int32_t left = epass_sx(ui->width, 20);
    int32_t right = ui->width - epass_sx(ui->width, 20);
    int32_t lx = x - width / 2;
    if (lx < left)
        lx = left;
    if (lx + width > right)
        lx = right - width;
    lv_obj_set_x(ui->nav_cursor_page, lx);
    hide(ui->nav_cursor_page, false);
}

static void nav_progress_step(ebook_ui_t *ui, int dir, uint32_t held_ms)
{
    if (!ui->engine || !ui->reader_pages || ui->page_pending)
        return;
    static const epass_ramp_tier_t short_tiers[] = {
        {0u, 1u}, {800u, 2u}, {1600u, 5u}, {2600u, 10u}
    };
    static const epass_ramp_tier_t medium_tiers[] = {
        {0u, 1u}, {800u, 3u}, {1600u, 8u}, {2600u, 20u}
    };
    static const epass_ramp_tier_t long_tiers[] = {
        {0u, 1u}, {800u, 5u}, {1600u, 12u}, {2600u, 30u}
    };
    const epass_ramp_tier_t *tiers = short_tiers;
    size_t tier_count = sizeof short_tiers / sizeof short_tiers[0];
    if (ui->reader_pages > 600) {
        tiers = long_tiers;
    } else if (ui->reader_pages > 200) {
        tiers = medium_tiers;
    }
    unsigned step = epass_ramp_step(tiers, tier_count, held_ms);
    uint32_t duration = ui->reader_pages > 1 ? (uint32_t)(ui->reader_pages - 1) : 0;
    uint32_t next = epass_timeline_move((uint32_t)ui->nav_preview_page, duration, dir, step);
    ui->nav_preview_page = (size_t)next;
    nav_update_cursor(ui, lv_tick_get());
}

static void nav_enter_progress_edit(ebook_ui_t *ui)
{
    if (!ui->engine || ui->page_pending)
        return;
    ui->nav_mode = NAV_PROGRESS_EDIT;
    ui->nav_focus = NAV_BTN_PROGRESS;
    epass_adjust_cancel(&ui->nav_adjust);
    ui->nav_preview_page = ui->reader_current;
    ui->nav_cursor_valid = false;
    nav_set_focus(ui);
    nav_refresh_actual(ui);
    nav_update_cursor(ui, lv_tick_get());
}

static void nav_exit_progress_edit(ebook_ui_t *ui)
{
    if (ui->nav_mode != NAV_PROGRESS_EDIT)
        return;
    epass_adjust_cancel(&ui->nav_adjust);
    ui->nav_mode = NAV_CONSOLE;
    ui->nav_preview_page = ui->reader_current;
    ui->nav_focus = NAV_BTN_PROGRESS;
    nav_hide_cursor(ui);
    nav_set_focus(ui);
    nav_refresh_actual(ui);
}

static void nav_open(ebook_ui_t *ui)
{
    if (!ui->engine || ui->page_pending)
        return;
    ui->nav_mode = NAV_CONSOLE;
    ui->nav_focus = NAV_BTN_PROGRESS;
    ui->nav_preview_page = ui->reader_current;
    ui->page_held = HAL_KEY_COUNT;
    epass_adjust_cancel(&ui->nav_adjust);
    ui->reader_enter_down = false;
    ui->reader_enter_long_fired = false;
    hide(ui->nav_root, false);
    nav_hide_cursor(ui);
    nav_set_focus(ui);
    nav_refresh_actual(ui);
}

static void nav_close(ebook_ui_t *ui)
{
    ui->nav_mode = NAV_HIDDEN;
    ui->nav_focus = NAV_BTN_PROGRESS;
    ui->nav_preview_page = ui->reader_current;
    epass_adjust_cancel(&ui->nav_adjust);
    ui->reader_enter_down = false;
    ui->reader_enter_long_fired = false;
    hide(ui->nav_root, true);
    nav_hide_cursor(ui);
    reset_input(ui);
}

static void open_quick_menu(ebook_ui_t *ui)
{
    const char *items[] = {tr(ui, "添加书签", "Add bookmark")};
    ui->reader_enter_long_fired = true;
    ui->reader_enter_down = false;
    ui->reader_quick_swallow_release = true;
    epass_popup_menu_open(&ui->popup, tr(ui, "快捷操作", "Quick actions"), NULL,
                          items, 1, 0, 0, POPUP_QUICK);
}

static void open_image_picker(ebook_ui_t *ui)
{
    if (!ui->engine || ui->page_pending)
        return;
    size_t count = ebook_engine_page_image_count(ui->engine);
    if (!count) {
        toast_show(ui, tr(ui, "当前页没有可查看的图片", "No viewable image on this page"));
        lv_obj_move_foreground(ui->reader_toast);
        return;
    }
    size_t shown = count < EPASS_POPUP_MAX_ITEMS ? count : EPASS_POPUP_MAX_ITEMS;
    char labels[EPASS_POPUP_MAX_ITEMS][32];
    const char *items[EPASS_POPUP_MAX_ITEMS];
    for (size_t i = 0; i < shown; ++i) {
        snprintf(labels[i], sizeof labels[i], tr(ui, "图片 %zu", "Image %zu"), i + 1);
        items[i] = labels[i];
    }
    char title[80], sub[64];
    snprintf(title, sizeof title, tr(ui, "选择图片（共 %zu 张）", "Choose image (%zu)"), count);
    if (count > shown)
        snprintf(sub, sizeof sub, tr(ui, "仅显示前 %zu 张", "Showing first %zu"), shown);
    else
        sub[0] = 0;
    epass_popup_menu_open(&ui->popup, title, sub[0] ? sub : NULL, items, shown, 0, 0,
                          POPUP_IMAGE_LIST);
}

static void close_image_view(ebook_ui_t *ui)
{
    ui->image_view_open = false;
    lv_image_set_src(ui->image_view_image, NULL);
    hide(ui->image_view_root, true);
    reset_input(ui);
}

static void open_image_viewer(ebook_ui_t *ui, size_t index)
{
    if (!ui->engine || ui->page_pending)
        return;
    size_t pixels = (size_t)ui->width * (size_t)ui->height;
    if (!ui->image_view_pixels || ui->image_view_pixel_count < pixels) {
        uint16_t *grown = realloc(ui->image_view_pixels, pixels * 2u);
        if (!grown) {
            toast_show(ui, tr(ui, "内存不足，无法显示图片", "Not enough memory for image"));
            lv_obj_move_foreground(ui->reader_toast);
            return;
        }
        ui->image_view_pixels = grown;
        ui->image_view_pixel_count = pixels;
    }
    ebook_result_t result = ebook_engine_render_page_image(
        ui->engine, index, ui->image_view_pixels, ui->image_view_pixel_count,
        ui->width, ui->height);
    if (result != EBOOK_OK) {
        toast_show(ui, tr(ui, "无法显示这张图片", "Cannot show this image"));
        lv_obj_move_foreground(ui->reader_toast);
        return;
    }
    memset(&ui->image_view_dsc, 0, sizeof ui->image_view_dsc);
    ui->image_view_dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    ui->image_view_dsc.header.cf = LV_COLOR_FORMAT_RGB565;
    ui->image_view_dsc.header.w = (uint32_t)ui->width;
    ui->image_view_dsc.header.h = (uint32_t)ui->height;
    ui->image_view_dsc.header.stride = (uint32_t)ui->width * 2u;
    ui->image_view_dsc.data_size = (uint32_t)pixels * 2u;
    ui->image_view_dsc.data = (const uint8_t *)ui->image_view_pixels;
    nav_close(ui);
    lv_image_set_src(ui->image_view_image, &ui->image_view_dsc);
    ui->image_view_open = true;
    hide(ui->image_view_root, false);
}

static void nav_activate(ebook_ui_t *ui)
{
    switch (ui->nav_focus) {
    case NAV_BTN_PROGRESS:
        nav_enter_progress_edit(ui);
        break;
    case NAV_BTN_TOC:
        nav_close(ui);
        open_toc(ui);
        break;
    case NAV_BTN_BOOKMARKS:
        nav_close(ui);
        open_bookmarks(ui);
        break;
    case NAV_BTN_IMAGE:
        open_image_picker(ui);
        break;
    case NAV_BTN_SETTINGS:
        nav_close(ui);
        ui->settings_return = VIEW_READER;
        ui->selected = 0;
        (void)save_reader_progress(ui);
        enter_picker(ui, VIEW_SETTINGS);
        break;
    case NAV_BTN_DETAILS:
        nav_close(ui);
        open_details(ui);
        break;
    default:
        break;
    }
}

static void handle_nav_key(ebook_ui_t *ui, const hal_input_event_t *event)
{
    uint32_t now = lv_tick_get();
    if (ui->nav_mode == NAV_CONSOLE) {
        int dir = event->key == HAL_KEY_1 ? -1 : event->key == HAL_KEY_2 ? 1 : 0;
        feedback(ui, event, dir ? (dir < 0 ? "左移" : "右移") : event->key == HAL_KEY_3 ? "打开" : "收起",
                 NULL);
        if (event->key == HAL_KEY_1 || event->key == HAL_KEY_2) {
            if (!event->pressed)
                return;
            ui->nav_focus = (unsigned)(((int)ui->nav_focus + NAV_BTN_COUNT + dir) % NAV_BTN_COUNT);
            nav_set_focus(ui);
        } else if (event->key == HAL_KEY_3) {
            if (event->pressed)
                nav_activate(ui);
        } else if (event->key == HAL_KEY_4) {
            if (event->pressed)
                nav_close(ui);
        }
        return;
    }
    if (ui->nav_mode != NAV_PROGRESS_EDIT || ui->page_pending)
        return;
    {
        int dir = event->key == HAL_KEY_1 ? -1 : event->key == HAL_KEY_2 ? 1 : 0;
        feedback(ui, event, dir ? (dir < 0 ? "减页" : "加页") : "完成",
                 dir ? "加速跳页" : NULL);
    }
    if (event->key == HAL_KEY_1 || event->key == HAL_KEY_2) {
        int dir = event->key == HAL_KEY_1 ? -1 : 1;
        if (event->pressed) {
            if (!event->repeat && ui->nav_adjust.dir == 0)
                epass_adjust_begin(&ui->nav_adjust, dir, now);
        } else if (ui->nav_adjust.dir == dir) {
            bool was_repeated = ui->nav_adjust.repeated;
            epass_adjust_release_t result = epass_adjust_end(&ui->nav_adjust, dir, now);
            if (result == EPASS_ADJUST_SHORT ||
                (result == EPASS_ADJUST_LONG && !was_repeated))
                nav_progress_step(ui, dir, 0);
            if (result != EPASS_ADJUST_NONE && ui->nav_preview_page != ui->reader_current)
                reader_request_page(ui, ui->nav_preview_page);
        }
    } else if (event->key == HAL_KEY_3 || event->key == HAL_KEY_4) {
        if (event->pressed)
            nav_exit_progress_edit(ui);
    }
}

static void nav_tick(ebook_ui_t *ui, uint32_t now)
{
    if (ui->nav_mode != NAV_PROGRESS_EDIT)
        return;
    if (!ui->page_pending && ui->nav_adjust.dir) {
        uint32_t held = 0;
        if (epass_adjust_poll_ex(&ui->nav_adjust, now, 160u, &held))
            nav_progress_step(ui, ui->nav_adjust.dir, held);
    }
    nav_update_cursor(ui, now);
}

static void reader_enter_tick(ebook_ui_t *ui, uint32_t now)
{
    if (!ui->reader_enter_down || ui->reader_enter_long_fired || ui->page_pending ||
        !ui->engine)
        return;
    if ((int32_t)(now - ui->reader_enter_down_at) >= (int32_t)EPASS_KEY_HOLD_MS)
        open_quick_menu(ui);
}

