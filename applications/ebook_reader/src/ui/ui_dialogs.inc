/* ---------- popup / confirm / prompt results ---------- */

static void handle_popup_result(ebook_ui_t *ui, epass_dialog_result_t result)
{
    if (result < EPASS_DIALOG_ITEM_BASE)
        return;
    int index = (int)result - EPASS_DIALOG_ITEM_BASE;
    if (ui->popup.tag == POPUP_BOOK_LIST) {
        if (index == 0) {
            if (ui->view == VIEW_RECENT)
                open_recent_index(ui, ui->selected, false);
            else
                open_library_index(ui, ui->selected, false);
        } else if (index == 1) {
            if (ui->view == VIEW_RECENT)
                open_recent_index(ui, ui->selected, true);
            else
                open_library_index(ui, ui->selected, true);
        } else if (ui->view == VIEW_RECENT && index == 2) {
            if (ebook_recent_remove(&ui->recent, ui->selected)) {
                (void)ebook_recent_save(&ui->recent);
                if (ui->selected >= ui->recent.count)
                    ui->selected = ui->recent.count ? ui->recent.count - 1 : 0;
                refresh_picker(ui);
            }
        } else if (ui->view == VIEW_RECENT && index == 3) {
            epass_confirm_open(&ui->confirm, tr(ui, "清空全部历史？", "Clear all history?"),
                               tr(ui, "将移除所有最近阅读记录", "Remove all recent reading entries"),
                               tr(ui, "取消", "Cancel"), tr(ui, "清空", "Clear"),
                               true, 0, CONFIRM_CLEAR_RECENT);
        }
    } else if (ui->popup.tag == POPUP_BOOKMARKS) {
        if (index == 0)
            bookmark_jump(ui, ui->selected);
        else if (index == 1)
            confirm_delete_bookmark(ui);
        else if (index == 2)
            refresh_picker(ui);
    } else if (ui->popup.tag == POPUP_QUICK) {
        if (index == 0)
            add_bookmark(ui);
        else if (index == 1) {
            (void)save_reader_progress(ui);
            ui->help_requested = true;
            ui->should_exit = true;
        }
    } else if (ui->popup.tag == POPUP_IMAGE_LIST) {
        open_image_viewer(ui, (size_t)index);
    } else if (ui->popup.tag == POPUP_IMAGE_MENU) {
        img_handle_popup_result(ui, index);
    }
}

static void handle_confirm_result(ebook_ui_t *ui, epass_dialog_result_t result)
{
    if (result != EPASS_DIALOG_CONFIRM)
        return;
    if (ui->confirm.tag == CONFIRM_CLEAR_CACHE) {
        if (ui->engine || ui->page_pending) {
            lv_label_set_text(ui->picker.status,
                              tr(ui, "请先关闭书籍后再清空缓存", "Close the book first"));
            return;
        }
        ebook_cache_clear();
        refresh_picker(ui);
        lv_label_set_text(ui->picker.status,
                          tr(ui, "阅读缓存已清空", "Reading cache cleared"));
        return;
    }
    if (ui->confirm.tag == CONFIRM_CLEAR_RECENT) {
        ebook_recent_clear(&ui->recent);
        (void)ebook_recent_save(&ui->recent);
        ui->selected = 0;
        refresh_picker(ui);
        return;
    }
    if (ui->confirm.tag != CONFIRM_DELETE_BOOKMARK)
        return;
    bool removed = ebook_bookmark_remove(&ui->progress, (int)ui->selected);
    if (!removed)
        return;
    bool saved = save_reader_progress(ui);
    if (ui->progress.bookmark_count <= 0) {
        show_reader(ui);
        if (saved)
            toast_show(ui, tr(ui, "书签已删除", "Bookmark deleted"));
        else
            toast_show(ui, tr(ui, "书签已删除，但保存失败", "Bookmark removed, but saving failed"));
        return;
    }
    if (ui->selected >= (size_t)ui->progress.bookmark_count)
        ui->selected = (size_t)ui->progress.bookmark_count - 1;
    refresh_picker(ui);
    lv_label_set_text(ui->picker.status, saved
                                             ? tr(ui, "书签已删除", "Bookmark deleted")
                                             : tr(ui, "保存失败，请检查存储卡", "Save failed; check the card"));
}

static void handle_prompt_event(ebook_ui_t *ui, const hal_input_event_t *event)
{
    epass_edit_result_t result = epass_editor_event(&ui->editor, event, lv_tick_get());
    if (result == EPASS_EDIT_CHANGED) {
        refresh_prompt(ui);
        return;
    }
    if (result != EPASS_EDIT_SAVE && result != EPASS_EDIT_CANCEL)
        return;
    int kind = ui->prompt_kind;
    int option = ui->editing_option;
    int value = ui->editor.value;
    char pending[PATH_MAX];
    ebook_view_t pending_return = ui->pending_return;
    size_t pending_row = ui->pending_row;
    bool pending_external = ui->pending_external;
    if (kind == PROMPT_RESUME)
        snprintf(pending, sizeof pending, "%s", ui->pending_path);
    hide_prompt(ui);
    epass_key_indicator_clear(&ui->indicator);
    if (kind == PROMPT_SETTING) {
        if (result == EPASS_EDIT_SAVE)
            commit_setting(ui, option, value);
    } else if (kind == PROMPT_RESUME) {
        if (result == EPASS_EDIT_SAVE)
            open_book_now(ui, pending, pending_return, pending_row, pending_external, value == 1);
    } else if (kind == PROMPT_JUMP && result == EPASS_EDIT_SAVE) {
        reader_request_page(ui, (size_t)value);
        show_reader(ui);
    }
}

/* ---------- list input ---------- */

static void list_activate(ebook_ui_t *ui)
{
    switch (ui->view) {
    case VIEW_LIBRARY:
        if (ui->selected < ui->browse_model.files.count && ebook_row_is_dir(ui, ui->selected)) {
            char dir[PATH_MAX];
            snprintf(dir, sizeof dir, "%s", ui->browse_model.files.names[ui->selected]);
            size_t dl = strlen(dir);
            if (dl && dir[dl - 1] == '/')
                dir[dl - 1] = 0;
            if (!ebook_view_enter(ui, dir)) {
                lv_label_set_text(ui->picker.status,
                                  tr(ui, "无法打开目录", "Cannot open folder"));
                break;
            }
            refresh_picker(ui);
        } else
            open_library_index(ui, ui->selected, false);
        break;
    case VIEW_RECENT: open_recent_index(ui, ui->selected, false); break;
    case VIEW_SETTINGS:
        if ((int)ui->selected == SET_CLEAR_CACHE) {
            if (ui->engine || ui->page_pending) {
                lv_label_set_text(ui->picker.status,
                                  tr(ui, "请先关闭书籍后再清空缓存", "Close the book first"));
            } else {
                uint64_t bytes = ebook_cache_bytes();
                if (bytes == 0) {
                    lv_label_set_text(ui->picker.status,
                                      tr(ui, "当前没有阅读缓存", "No reading cache to clear"));
                } else {
                    char msg[96];
                    if (bytes < 1024u * 1024u)
                        snprintf(msg, sizeof msg,
                                 tr(ui, "将释放约 %llu KB，书籍与进度保留",
                                    "Frees about %llu KB; books and progress stay"),
                                 (unsigned long long)((bytes + 1023u) / 1024u));
                    else
                        snprintf(msg, sizeof msg,
                                 tr(ui, "将释放约 %.1f MB，书籍与进度保留",
                                    "Frees about %.1f MB; books and progress stay"),
                                 (double)bytes / (1024.0 * 1024.0));
                    epass_confirm_open(&ui->confirm,
                                       tr(ui, "清空阅读缓存？", "Clear reading cache?"),
                                       msg, tr(ui, "取消", "Cancel"), tr(ui, "清空", "Clear"),
                                       true, 0, CONFIRM_CLEAR_CACHE);
                }
            }
        } else if (ui->engine && ui->page_pending)
            lv_label_set_text(ui->picker.status,
                              tr(ui, "正在应用版式，请稍候", "Applying layout; please wait"));
        else
            open_setting_editor(ui);
        break;
    case VIEW_TOC:
        if (ui->engine && ebook_engine_go_to_toc(ui->engine, ui->selected) == EBOOK_OK) {
            size_t page = ebook_engine_current_page(ui->engine);
            reader_request_page(ui, page);
            show_reader(ui);
        } else {
            lv_label_set_text(ui->picker.status, tr(ui, "无法跳转到该章节", "Cannot open this chapter"));
        }
        break;
    case VIEW_BOOKMARKS: bookmark_jump(ui, ui->selected); break;
    default: break;
    }
}

static void list_long_action(ebook_ui_t *ui)
{
    if (ui->view == VIEW_LIBRARY) {
        if (ui->selected >= ui->browse_model.files.count)
            return;
        if (ebook_row_is_dir(ui, ui->selected))
            open_directory_details(ui);
        else
            open_book_list_popup(ui);
    } else if (ui->view == VIEW_RECENT)
        open_book_list_popup(ui);
    else if (ui->view == VIEW_BOOKMARKS)
        open_bookmark_popup(ui);
}

static bool list_has_long_action(const ebook_ui_t *ui)
{
    return ui->view == VIEW_LIBRARY || ui->view == VIEW_RECENT ||
           ui->view == VIEW_BOOKMARKS;
}

static void list_move(ebook_ui_t *ui, int dir)
{
    size_t count = picker_count(ui);
    if (!count)
        return;
    int n = (int)count;
    int next = ((int)ui->selected + dir) % n;
    if (next < 0)
        next += n;
    ui->selected = (size_t)next;
    refresh_picker(ui);
}

static void feedback_list(ebook_ui_t *ui, const hal_input_event_t *event)
{
    int dir = event->key == HAL_KEY_1 ? -1 : event->key == HAL_KEY_2 ? 1 : 0;
    const char *short_action, *long_action = NULL;
    if (dir)
        short_action = dir < 0 ? "上一项" : "下一项";
    else if (event->key == HAL_KEY_4)
        short_action = "返回";
    else if (ui->view == VIEW_SETTINGS)
        short_action = "修改";
    else if (ui->view == VIEW_TOC || ui->view == VIEW_BOOKMARKS)
        short_action = "跳转";
    else
        short_action = "阅读";
    if (event->key == HAL_KEY_3 && list_has_long_action(ui))
        long_action = "操作";
    feedback(ui, event, short_action, long_action);
}

