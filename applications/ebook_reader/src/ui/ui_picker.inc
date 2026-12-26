/* ---------- picker/list views ---------- */

static size_t picker_count(const ebook_ui_t *ui)
{
    switch (ui->view) {
    case VIEW_LIBRARY: return ui->browse_model.files.count;
    case VIEW_RECENT: return ui->recent.count;
    case VIEW_SETTINGS: return SET_COUNT;
    case VIEW_TOC: return ui->engine ? ebook_engine_toc_count(ui->engine) : 0;
    case VIEW_BOOKMARKS: return (size_t)ui->progress.bookmark_count;
    default: return 0;
    }
}

static const char *picker_name(void *context, size_t index)
{
    ebook_ui_t *ui = context;
    switch (ui->view) {
    case VIEW_LIBRARY:
        return index < ui->browse_model.files.count ? ui->browse_model.files.names[index] : "";
    case VIEW_RECENT: {
        static char text[EBOOK_NAME_MAX];
        char base[EBOOK_NAME_MAX];
        if (index >= ui->recent.count)
            return "";
        epass_browse_display_name(ui->recent.items[index].name, base, sizeof base);
        display_name(base, text, sizeof text);
        return text;
    }
    case VIEW_SETTINGS:
        return setting_name(ui, (int)index);
    case VIEW_TOC:
        if (!ui->engine || ebook_engine_toc_get(ui->engine, index, ui->row_buf,
                                                sizeof ui->row_buf) != EBOOK_OK)
            return "…";
        return ui->row_buf;
    case VIEW_BOOKMARKS:
        return index < (size_t)ui->progress.bookmark_count
                   ? ui->progress.bookmarks[index].label : "";
    default:
        return "";
    }
}

static const char *picker_display_name(void *context, size_t index)
{
    ebook_ui_t *ui = context;
    static char text[EBOOK_NAME_MAX];
    epass_browse_display_name(index < ui->browse_model.files.count ? ui->browse_model.files.names[index] : "",
                              text, sizeof text);
    return text;
}

static epass_browse_tag_t picker_row_tag(void *context, size_t index)
{
    ebook_ui_t *ui = context;
    return ebook_row_is_dir(ui, index) ? EPASS_BROWSE_TAG_DIRECTORY : EPASS_BROWSE_TAG_NONE;
}

static const char *picker_heading(const ebook_ui_t *ui)
{
    switch (ui->view) {
    case VIEW_LIBRARY: return tr(ui, "书架", "Library");
    case VIEW_RECENT: return tr(ui, "最近阅读", "Recent");
    case VIEW_SETTINGS: return tr(ui, "阅读设置", "Reading settings");
    case VIEW_TOC: return tr(ui, "目录", "Contents");
    case VIEW_BOOKMARKS: return tr(ui, "书签", "Bookmarks");
    default: return "";
    }
}

static void picker_default_status(ebook_ui_t *ui)
{
    const char *text = "";
    switch (ui->view) {
    case VIEW_LIBRARY:
        if (ui->scan_failed)
            text = tr(ui, "无法读取 /sd/ebook", "Cannot read /sd/ebook");
        else if (!ui->browse_model.files.count)
            text = tr(ui, "暂无书籍，请放入 EPUB / TXT", "No books; put EPUB / TXT here");
        break;
    case VIEW_RECENT:
        if (!ui->recent.count)
            text = tr(ui, "暂无阅读记录", "No recent books");
        break;
    default:
        break;
    }
    lv_label_set_text(ui->picker.status, text);
}

static void refresh_picker(ebook_ui_t *ui)
{
    size_t count = picker_count(ui);
    if (!count)
        ui->selected = 0;
    else if (ui->selected >= count)
        ui->selected = count - 1;
    bool is_settings = ui->view == VIEW_SETTINGS;
    for (int i = 0; i < SET_COUNT; ++i)
        hide(ui->option_values[i], !is_settings);
    lv_label_set_text(ui->picker.heading, picker_heading(ui));
    if (ui->view == VIEW_LIBRARY)
        epass_browse_view_refresh(&ui->browse, count, ui->selected, picker_display_name,
                                  picker_row_tag, ui);
    else
        epass_picker_refresh(&ui->picker, count, ui->selected, picker_name, ui);
    char detail[EBOOK_NAME_MAX], subtitle[224], path[PATH_MAX], shown[EBOOK_NAME_MAX];
    detail[0] = subtitle[0] = 0;
    if (ui->view == VIEW_LIBRARY && count) {
        const char *name = ui->browse_model.files.names[ui->selected];
        if (ebook_row_is_dir(ui, ui->selected)) {
            epass_browse_display_name(name, detail, sizeof detail);
            size_t children =
                epass_browse_model_child_count(&ui->browse_model, ui->selected);
            if (ui->browse_model.browse_dir[0])
                snprintf(subtitle, sizeof subtitle, tr(ui, "%s/%s · %zu 项", "%s/%s · %zu items"),
                         EBOOK_DIR, ui->browse_model.browse_dir, children);
            else
                snprintf(subtitle, sizeof subtitle, tr(ui, "%s · %zu 项", "%s · %zu items"),
                         EBOOK_DIR, children);
        } else {
            display_name(name, shown, sizeof shown);
            snprintf(detail, sizeof detail, "%s", shown);
            ebook_book_id_t id;
            ebook_progress_t progress;
            memset(&id, 0, sizeof id);
            ebook_progress_init(&progress);
            bool have_id = book_path_from_name(name, path, sizeof path) &&
                           ebook_book_id_from_path(path, &id);
            bool have_progress = have_id && ebook_progress_load(path, &progress) && progress.valid;
            if (have_progress)
                snprintf(subtitle, sizeof subtitle, tr(ui, "%s · %.1f MB · 已读 %u%%",
                                                        "%s · %.1f MB · read %u%%"),
                         format_from_name(name), (double)id.bytes / 1048576.0, progress.percent);
            else
                snprintf(subtitle, sizeof subtitle, tr(ui, "%s · %.1f MB · 未读 0%%",
                                                        "%s · %.1f MB · unread 0%%"),
                         format_from_name(name), (double)id.bytes / 1048576.0);
        }
    } else if (ui->view == VIEW_RECENT && count) {
        const ebook_recent_t *item = &ui->recent.items[ui->selected];
        char base[EBOOK_NAME_MAX];
        epass_browse_display_name(item->name, base, sizeof base);
        display_name(base, shown, sizeof shown);
        snprintf(detail, sizeof detail, "%s", shown);
        snprintf(subtitle, sizeof subtitle, tr(ui, "上次阅读 %u%%", "Last read %u%%"), item->percent);
    } else if (ui->view == VIEW_SETTINGS) {
        int option = (int)ui->selected;
        char value[48];
        snprintf(detail, sizeof detail, "%s", setting_name(ui, option));
        snprintf(subtitle, sizeof subtitle, "%s", setting_help(ui, option));
        for (int i = 0; i < SET_COUNT; ++i) {
            setting_value(ui, i, setting_current(ui, i), value, sizeof value);
            lv_label_set_text(ui->option_values[i], value);
        }
    } else if (ui->view == VIEW_TOC && count) {
        char label[256];
        if (ebook_engine_toc_get(ui->engine, ui->selected, label, sizeof label) != EBOOK_OK)
            snprintf(label, sizeof label, "%s", "…");
        snprintf(detail, sizeof detail, "%s", label);
    } else if (ui->view == VIEW_BOOKMARKS && count) {
        snprintf(detail, sizeof detail, "%s", ui->progress.bookmarks[ui->selected].label);
    }
    epass_picker_set_info(&ui->picker, detail, subtitle, NULL);
    picker_default_status(ui);
}

static void refresh_picker_fade(ebook_ui_t *ui)
{
    bool fade = ui->fade_ready && ui->platform && ui->platform->display;
    if (fade)
        epass_fade_run(&ui->platform->fade, 0, 255, 75);
    refresh_picker(ui);
    if (fade) {
        lv_refr_now(ui->platform->display);
        epass_fade_run(&ui->platform->fade, 255, 0, 75);
    }
}

static void enter_picker(ebook_ui_t *ui, ebook_view_t view)
{
    bool fade = ui->fade_ready && ui->view != view && ui->platform && ui->platform->display;
    if (fade)
        epass_fade_run(&ui->platform->fade, 0, 255, 75);
    ui->view = view;
    hide(ui->home, true);
    hide(ui->reader_root, true);
    hide(ui->picker.root, false);
    reset_input(ui);
    refresh_picker(ui);
    if (fade) {
        lv_refr_now(ui->platform->display);
        epass_fade_run(&ui->platform->fade, 255, 0, 75);
    }
}

static void leave_picker(ebook_ui_t *ui)
{
    if (ui->view == VIEW_SETTINGS && ui->settings_return == VIEW_READER && ui->engine) {
        show_reader(ui);
        return;
    }
    if (ui->view == VIEW_TOC || ui->view == VIEW_BOOKMARKS) {
        if (ui->engine) {
            show_reader(ui);
            return;
        }
    }
    show_home(ui);
}

