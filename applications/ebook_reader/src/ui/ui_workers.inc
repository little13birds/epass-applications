/* ---------- render worker ---------- */

static void open_phase_changed(void *user, ebook_open_phase_t phase)
{
    ebook_ui_t *ui = user;
    pthread_mutex_lock(&ui->render_mu);
    ui->open_phase = phase;
    pthread_mutex_unlock(&ui->render_mu);
}

/* Resolve a text anchor against the new layout. Legacy state or an invalid
 * anchor falls back to the old reading fraction, never the old page number. */
static size_t restore_position(ebook_engine_t *engine, char *location,
                               unsigned position)
{
    bool clamped = false;
    if (location[0] && ebook_engine_go_to_location(engine, location, &clamped) == EBOOK_OK &&
        !clamped)
        return ebook_engine_current_page(engine);
    location[0] = 0;
    size_t pages = ebook_engine_page_count(engine);
    size_t target = pages > 1
                        ? (size_t)(((uint64_t)position * (pages - 1) + EBOOK_POSITION_SCALE / 2) /
                                   EBOOK_POSITION_SCALE)
                        : 0;
    if (ebook_engine_go_to_page(engine, target) != EBOOK_OK)
        (void)ebook_engine_go_to_page(engine, 0);
    return ebook_engine_current_page(engine);
}

static void *render_worker_main(void *arg)
{
    ebook_ui_t *ui = arg;
    (void)setpriority(PRIO_PROCESS, 0, 10);
    for (;;) {
        pthread_mutex_lock(&ui->render_mu);
        while (!ui->render_stop && !ui->render_has_job)
            pthread_cond_wait(&ui->render_cv, &ui->render_mu);
        if (ui->render_stop) {
            pthread_mutex_unlock(&ui->render_mu);
            break;
        }
        int kind = ui->render_job_kind;
        size_t image_index = ui->image_job_index;
        ebook_engine_t *engine = ui->render_engine;
        uint16_t *pixels = ui->render_pixels;
        size_t capacity = ui->render_capacity;
        uint32_t seq = ui->render_job_seq;
        char open_path[PATH_MAX] = "";
        ebook_style_t open_style = {0};
        ebook_progress_t open_progress;
        ebook_book_id_t open_id;
        bool open_resume = false, open_have = false;
        ebook_style_t style = {0}, rollback_style = {0};
        char style_location[EBOOK_LOCATION_MAX] = "";
        unsigned style_position = 0;
        bool style_ok = false, style_rollback = false;
        size_t style_pages = 0, style_current = 0;
        ebook_progress_init(&open_progress);
        ebook_book_id_clear(&open_id);
        if (kind == 1) {
            snprintf(open_path, sizeof open_path, "%s", ui->open_path);
            open_style = ui->open_style;
            open_progress = ui->open_progress;
            open_id = ui->open_id;
            open_resume = ui->open_resume;
            open_have = ui->open_have_progress;
        } else if (kind == 2) {
            style = ui->render_style;
            rollback_style = ui->render_rollback_style;
            snprintf(style_location, sizeof style_location, "%s", ui->render_style_location);
            style_position = ui->render_style_position;
        }
        pthread_mutex_unlock(&ui->render_mu);

        ebook_result_t result = EBOOK_OK;
        uint16_t *image = NULL;
        int w = 0, h = 0, orig_w = 0, orig_h = 0;
        ebook_engine_t *opened = NULL;
        size_t opened_pages = 0, opened_current = 0;
        ebook_progress_t opened_progress;
        ebook_progress_init(&opened_progress);
        if (kind == 1) {
            char cache_dir[512];
            if (!ebook_cache_dir_path(cache_dir, sizeof(cache_dir), true))
                cache_dir[0] = '\0';
            opened = ebook_engine_open_cached(open_path, &open_style, cache_dir,
                                              open_phase_changed, ui, &result);
            if (opened) {
                opened_pages = ebook_engine_page_count(opened);
                if (!opened_pages) {
                    ebook_engine_close(opened);
                    opened = NULL;
                    result = EBOOK_ERR_INVALID_BOOK;
                } else {
                    opened_progress = open_progress;
                    opened_progress.bytes = open_id.bytes;
                    opened_progress.mtime = open_id.mtime;
                    size_t page = 0;
                    if (open_resume && open_have && opened_progress.valid)
                        page = restore_position(opened, opened_progress.location,
                                                opened_progress.position);
                    else
                        opened_progress.location[0] = 0;
                    opened_current = page;
                    opened_progress.position = reading_position(page, opened_pages);
                    opened_progress.percent =
                        opened_pages <= 1 ? 100u
                                          : (unsigned)(page * 100u / (opened_pages - 1));
                    opened_progress.valid = true;
                    result = EBOOK_OK;
                }
            }
        } else if (kind == 2) {
            result = engine ? ebook_engine_set_style(engine, &style) : EBOOK_ERR_STATE;
            if (result == EBOOK_OK) {
                size_t pages = ebook_engine_page_count(engine);
                if (!pages) {
                    result = EBOOK_ERR_RENDER;
                } else {
                    style_pages = pages;
                    style_current = restore_position(engine, style_location,
                                                     style_position);
                    style_ok = true;
                }
            }
            if (!style_ok && engine &&
                ebook_engine_set_style(engine, &rollback_style) == EBOOK_OK) {
                size_t pages = ebook_engine_page_count(engine);
                if (pages) {
                    style_pages = pages;
                    style_current = restore_position(engine, style_location,
                                                     style_position);
                    style_rollback = true;
                }
            }
        } else if (kind == 3) {
            result = ebook_engine_decode_page_image(engine, image_index, 1024,
                                                    &image, &w, &h, &orig_w, &orig_h);
        } else {
            result = engine ? ebook_engine_render_page(engine, pixels, capacity,
                                                       NULL, NULL)
                            : EBOOK_ERR_STATE;
        }
        pthread_mutex_lock(&ui->render_mu);
        if (kind == 1) {
            ui->open_done_engine = opened;
            ui->open_done_pages = opened_pages;
            ui->open_done_current = opened_current;
            ui->open_done_progress = opened_progress;
        } else if (kind == 2) {
            memcpy(ui->render_style_location, style_location, sizeof style_location);
            ui->style_done_ok = style_ok;
            ui->style_rollback_ok = style_rollback;
            ui->style_done_pages = style_pages;
            ui->style_done_current = style_current;
        }
        if (kind == 3) {
            ui->image_done_pixels = image;
            ui->image_done_w = w;
            ui->image_done_h = h;
            ui->image_done_orig_w = orig_w;
            ui->image_done_orig_h = orig_h;
        }
        ui->render_done_result = result;
        ui->render_done_seq = seq;
        ui->render_done = true;
        ui->render_has_job = false;
        pthread_cond_broadcast(&ui->render_cv);
        pthread_mutex_unlock(&ui->render_mu);
    }
    return NULL;
}

static void render_worker_stop(ebook_ui_t *ui)
{
    if (!ui->render_worker_ready)
        return;
    pthread_mutex_lock(&ui->render_mu);
    ui->render_stop = true;
    pthread_cond_broadcast(&ui->render_cv);
    pthread_mutex_unlock(&ui->render_mu);
    pthread_join(ui->render_thread, NULL);
    ui->render_worker_ready = false;
    pthread_cond_destroy(&ui->render_cv);
    pthread_mutex_destroy(&ui->render_mu);
}

static void render_request(ebook_ui_t *ui, uint32_t seq)
{
    pthread_mutex_lock(&ui->render_mu);
    ui->render_job_kind = 0;
    ui->render_engine = ui->engine;
    ui->render_pixels = ui->pixels;
    ui->render_capacity = ui->pixel_count;
    ui->render_job_seq = seq;
    ui->render_done = false;
    ui->render_has_job = true;
    pthread_cond_signal(&ui->render_cv);
    pthread_mutex_unlock(&ui->render_mu);
}

static void open_request(ebook_ui_t *ui, uint32_t seq)
{
    pthread_mutex_lock(&ui->render_mu);
    ui->render_job_kind = 1;
    ui->open_phase = EBOOK_OPEN_CHECK;
    ui->render_job_seq = seq;
    ui->render_done = false;
    ui->render_has_job = true;
    pthread_cond_signal(&ui->render_cv);
    pthread_mutex_unlock(&ui->render_mu);
}

static void style_request(ebook_ui_t *ui, uint32_t seq)
{
    pthread_mutex_lock(&ui->render_mu);
    ui->render_job_kind = 2;
    ui->render_engine = ui->engine;
    ui->render_job_seq = seq;
    ui->render_done = false;
    ui->render_has_job = true;
    pthread_cond_signal(&ui->render_cv);
    pthread_mutex_unlock(&ui->render_mu);
}

/* Single background progress writer. Submitting again while a write is in
 * progress replaces the queued snapshot, so the newest page always wins and
 * the UI never waits for fsync during normal reading. */
static void *progress_writer_main(void *arg)
{
    ebook_ui_t *ui = arg;
    for (;;) {
        pthread_mutex_lock(&ui->save_mu);
        while (!ui->save_stop && !ui->save_has_job)
            pthread_cond_wait(&ui->save_cv, &ui->save_mu);
        if (ui->save_stop && !ui->save_has_job) {
            pthread_mutex_unlock(&ui->save_mu);
            break;
        }
        char path[PATH_MAX];
        snprintf(path, sizeof path, "%s", ui->save_path);
        ebook_progress_t progress = ui->save_progress;
        uint64_t seq = ui->save_pending_seq;
        ui->save_has_job = false;
        ui->save_busy = true;
        ui->save_running_seq = seq;
        pthread_mutex_unlock(&ui->save_mu);

        bool ok = ebook_progress_save(path, &progress);

        pthread_mutex_lock(&ui->save_mu);
        ui->save_last_ok = ok;
        ui->save_done_seq = seq;
        ui->save_busy = false;
        pthread_cond_broadcast(&ui->save_cv);
        pthread_mutex_unlock(&ui->save_mu);
    }
    return NULL;
}

static bool progress_writer_start(ebook_ui_t *ui)
{
    if (pthread_mutex_init(&ui->save_mu, NULL) != 0)
        return false;
    if (pthread_cond_init(&ui->save_cv, NULL) != 0) {
        pthread_mutex_destroy(&ui->save_mu);
        return false;
    }
    if (pthread_create(&ui->save_thread, NULL, progress_writer_main, ui) != 0) {
        pthread_cond_destroy(&ui->save_cv);
        pthread_mutex_destroy(&ui->save_mu);
        return false;
    }
    ui->save_worker_ready = true;
    return true;
}

static void progress_writer_stop(ebook_ui_t *ui)
{
    if (!ui->save_worker_ready)
        return;
    pthread_mutex_lock(&ui->save_mu);
    ui->save_stop = true;
    pthread_cond_broadcast(&ui->save_cv);
    pthread_mutex_unlock(&ui->save_mu);
    pthread_join(ui->save_thread, NULL);
    ui->save_worker_ready = false;
    pthread_cond_destroy(&ui->save_cv);
    pthread_mutex_destroy(&ui->save_mu);
}

static uint64_t progress_save_submit(ebook_ui_t *ui, const char *path,
                                     const ebook_progress_t *progress)
{
    if (!ui->save_worker_ready || !path || !progress)
        return 0;
    pthread_mutex_lock(&ui->save_mu);
    uint64_t seq = ui->save_pending_seq + 1;
    ui->save_pending_seq = seq;
    snprintf(ui->save_path, sizeof ui->save_path, "%s", path);
    ui->save_progress = *progress;
    ui->save_has_job = true;
    pthread_cond_signal(&ui->save_cv);
    pthread_mutex_unlock(&ui->save_mu);
    return seq;
}

static bool progress_save_wait(ebook_ui_t *ui, uint64_t seq)
{
    if (!seq || !ui->save_worker_ready)
        return false;
    pthread_mutex_lock(&ui->save_mu);
    while (ui->save_done_seq < seq)
        pthread_cond_wait(&ui->save_cv, &ui->save_mu);
    bool ok = ui->save_last_ok;
    pthread_mutex_unlock(&ui->save_mu);
    return ok;
}

