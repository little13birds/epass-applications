#define _POSIX_C_SOURCE 200809L
#include "state.h"
#include "library_db.h"
#include "sonix_paths.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool state_db_path(const char *dir, char *out, size_t cap)
{
    return sonix_user_db_path_for(dir, out, cap);
}

void sonix_state_copy_cfg(sonix_state_t *dst, const sonix_state_t *src)
{
    *dst = *src;
    dst->favs = NULL;
    dst->fav_count = 0;
    dst->fav_cap = 0;
    dst->counts = NULL;
    dst->count_len = 0;
    dst->count_cap = 0;
}

void sonix_state_init(sonix_state_t *state, const char *dir)
{
    memset(state, 0, sizeof(*state));
    if (dir && dir[0]) {
        snprintf(state->dir, sizeof(state->dir), "%s", dir);
    } else if (!sonix_data_dir_path(state->dir, sizeof(state->dir), false)) {
        snprintf(state->dir, sizeof(state->dir), "%s", SONIX_DATA_DIR);
    }
    state->volume = 10;
    state->play_mode = PLAY_MODE_NORMAL;
    state->cover_visible = true;
    state->vis_mode = VIS_MODE_OFF;
    state->lyrics_visible = false;
    state->resume_mode = SONIX_RESUME_PAUSED;
    state->startup_vol_cap = 0;
    state->rg_enabled = false;
    state->vis_fps_cap = 30;
    state->vis_delay_ms = -1;
}

void sonix_state_free(sonix_state_t *state)
{
    if (!state)
        return;
    for (size_t i = 0; i < state->fav_count; ++i)
        free(state->favs[i]);
    free(state->favs);
    for (size_t i = 0; i < state->count_len; ++i)
        free(state->counts[i].path);
    free(state->counts);
    memset(state, 0, sizeof(*state));
}

static void apply_setting_kv(void *ctx, const char *key, const char *val)
{
    sonix_state_t *state = ctx;
    if (!strcmp(key, "volume")) {
        unsigned v = (unsigned)strtoul(val, NULL, 10);
        if (v <= 100)
            state->volume = v;
    } else if (!strcmp(key, "play_mode")) {
        unsigned m = (unsigned)strtoul(val, NULL, 10);
        if (m < PLAY_MODE_COUNT)
            state->play_mode = (play_mode_t)m;
    } else if (!strcmp(key, "force_16bit")) {
        state->force_16bit = strtoul(val, NULL, 10) != 0;
    } else if (!strcmp(key, "cover_visible")) {
        state->cover_visible = strtoul(val, NULL, 10) != 0;
    } else if (!strcmp(key, "vis_mode")) {
        unsigned vm = (unsigned)strtoul(val, NULL, 10);
        if (vm < VIS_MODE_COUNT)
            state->vis_mode = (sonix_vis_mode_t)vm;
    } else if (!strcmp(key, "lyrics_visible")) {
        state->lyrics_visible = strtoul(val, NULL, 10) != 0;
    } else if (!strcmp(key, "resume_mode")) {
        unsigned rm = (unsigned)strtoul(val, NULL, 10);
        if (rm < SONIX_RESUME_COUNT)
            state->resume_mode = (sonix_resume_mode_t)rm;
    } else if (!strcmp(key, "startup_vol_cap")) {
        unsigned cap = (unsigned)strtoul(val, NULL, 10);
        if (cap <= 100)
            state->startup_vol_cap = cap;
    } else if (!strcmp(key, "rg_enabled")) {
        state->rg_enabled = strtoul(val, NULL, 10) != 0;
    } else if (!strcmp(key, "vis_fps_cap")) {
        unsigned fps = (unsigned)strtoul(val, NULL, 10);
        if (fps == 15 || fps == 22 || fps == 30)
            state->vis_fps_cap = fps;
    } else if (!strcmp(key, "vis_delay_ms")) {
        int dm = (int)strtol(val, NULL, 10);
        if (dm >= -1 && dm <= 300)
            state->vis_delay_ms = dm;
    } else if (!strcmp(key, "queue_idx")) {
        state->queue_idx = (unsigned)strtoul(val, NULL, 10);
    } else if (!strcmp(key, "last_browser_dir")) {
        size_t length = strnlen(val, sizeof(state->last_browser_dir) - 1);
        memcpy(state->last_browser_dir, val, length);
        state->last_browser_dir[length] = '\0';
    } else if (!strcmp(key, "last_ms")) {
        state->last_ms = (unsigned)strtoul(val, NULL, 10);
    } else if (!strcmp(key, "last_track")) {
        size_t length = strnlen(val, sizeof(state->last_track) - 1);
        memcpy(state->last_track, val, length);
        state->last_track[length] = '\0';
    }
}

void sonix_state_load(sonix_state_t *state)
{
    char db_path[320];
    if (!state || !state_db_path(state->dir, db_path, sizeof(db_path)))
        return;

    (void)music_db_settings_load(db_path, apply_setting_kv, state);

    char **favs = NULL;
    size_t fav_n = music_db_path_list_load(db_path, "favorites", &favs);
    if (favs && fav_n) {
        for (size_t i = 0; i < fav_n; ++i) {
            if (!favs[i] || !favs[i][0] || sonix_state_is_fav(state, favs[i])) {
                free(favs[i]);
                continue;
            }
            if (state->fav_count == state->fav_cap) {
                size_t next = state->fav_cap ? state->fav_cap * 2 : 32;
                char **arr = realloc(state->favs, next * sizeof(*arr));
                if (!arr) {
                    free(favs[i]);
                    continue;
                }
                state->favs = arr;
                state->fav_cap = next;
            }
            state->favs[state->fav_count++] = favs[i];
        }
        free(favs);
    } else {
        free(favs);
    }

    music_db_count_t *counts = NULL;
    size_t cnt_n = music_db_counts_load(db_path, &counts);
    if (counts && cnt_n) {
        for (size_t i = 0; i < cnt_n; ++i) {
            if (!counts[i].path || !counts[i].path[0] || !counts[i].count) {
                free(counts[i].path);
                continue;
            }
            if (state->count_len == state->count_cap) {
                size_t next = state->count_cap ? state->count_cap * 2 : 32;
                sonix_playcount_t *arr = realloc(state->counts, next * sizeof(*arr));
                if (!arr) {
                    free(counts[i].path);
                    continue;
                }
                state->counts = arr;
                state->count_cap = next;
            }
            state->counts[state->count_len++] = (sonix_playcount_t){counts[i].path, counts[i].count};
        }
        free(counts);
    } else {
        free(counts);
    }
}

bool sonix_state_save_cfg(const sonix_state_t *state)
{
    char db_path[320];
    if (!state || !state_db_path(state->dir, db_path, sizeof(db_path)))
        return false;
    char v_vol[16], v_mode[16], v_16[4], v_cov[4], v_vm[16], v_lyr[4];
    char v_res[16], v_cap[16], v_rg[4], v_fps[16], v_dly[16], v_qidx[16], v_ms[16];
    snprintf(v_vol, sizeof(v_vol), "%u", state->volume);
    snprintf(v_mode, sizeof(v_mode), "%u", (unsigned)state->play_mode);
    snprintf(v_16, sizeof(v_16), "%u", state->force_16bit ? 1u : 0u);
    snprintf(v_cov, sizeof(v_cov), "%u", state->cover_visible ? 1u : 0u);
    snprintf(v_vm, sizeof(v_vm), "%u", (unsigned)state->vis_mode);
    snprintf(v_lyr, sizeof(v_lyr), "%u", state->lyrics_visible ? 1u : 0u);
    snprintf(v_res, sizeof(v_res), "%u", (unsigned)state->resume_mode);
    snprintf(v_cap, sizeof(v_cap), "%u", state->startup_vol_cap);
    snprintf(v_rg, sizeof(v_rg), "%u", state->rg_enabled ? 1u : 0u);
    snprintf(v_fps, sizeof(v_fps), "%u", state->vis_fps_cap);
    snprintf(v_dly, sizeof(v_dly), "%d", state->vis_delay_ms);
    snprintf(v_qidx, sizeof(v_qidx), "%u", state->queue_idx);
    snprintf(v_ms, sizeof(v_ms), "%u", state->last_ms);
    const music_db_kv_t kvs[] = {
        {"volume", v_vol},
        {"play_mode", v_mode},
        {"force_16bit", v_16},
        {"cover_visible", v_cov},
        {"vis_mode", v_vm},
        {"lyrics_visible", v_lyr},
        {"resume_mode", v_res},
        {"startup_vol_cap", v_cap},
        {"rg_enabled", v_rg},
        {"vis_fps_cap", v_fps},
        {"vis_delay_ms", v_dly},
        {"queue_idx", v_qidx},
        {"last_ms", v_ms},
        {"last_browser_dir", state->last_browser_dir},
        {"last_track", state->last_track},
    };
    return music_db_settings_save(db_path, kvs, sizeof(kvs) / sizeof(kvs[0]));
}

bool sonix_state_save_favs_list(const char *dir, char *const *favs, size_t count)
{
    char db_path[320];
    if (!state_db_path(dir, db_path, sizeof(db_path)))
        return false;
    return music_db_path_list_save(db_path, "favorites", favs, count);
}

bool sonix_state_save_favs(const sonix_state_t *state)
{
    return state && sonix_state_save_favs_list(state->dir, state->favs, state->fav_count);
}

bool sonix_state_save_counts_list(const char *dir, const sonix_playcount_t *counts, size_t count)
{
    char db_path[320];
    if (!state_db_path(dir, db_path, sizeof(db_path)))
        return false;
    music_db_count_t *items = count ? calloc(count, sizeof(*items)) : NULL;
    if (count && !items)
        return false;
    for (size_t i = 0; i < count; ++i) {
        items[i].path = counts[i].path;
        items[i].count = counts[i].count;
    }
    bool ok = music_db_counts_save(db_path, items, count);
    free(items);
    return ok;
}

bool sonix_state_save_counts(const sonix_state_t *state)
{
    return state && sonix_state_save_counts_list(state->dir, state->counts, state->count_len);
}

char **sonix_state_clone_favs(const sonix_state_t *state, size_t *count_out)
{
    if (count_out)
        *count_out = 0;
    if (!state || !state->fav_count)
        return NULL;
    char **out = calloc(state->fav_count, sizeof(*out));
    if (!out)
        return NULL;
    for (size_t i = 0; i < state->fav_count; ++i) {
        out[i] = strdup(state->favs[i] ? state->favs[i] : "");
        if (!out[i]) {
            sonix_state_free_favs(out, i);
            return NULL;
        }
    }
    if (count_out)
        *count_out = state->fav_count;
    return out;
}

void sonix_state_free_favs(char **favs, size_t count)
{
    if (!favs)
        return;
    for (size_t i = 0; i < count; ++i)
        free(favs[i]);
    free(favs);
}

sonix_playcount_t *sonix_state_clone_counts(const sonix_state_t *state, size_t *count_out)
{
    if (count_out)
        *count_out = 0;
    if (!state || !state->count_len)
        return NULL;
    sonix_playcount_t *out = calloc(state->count_len, sizeof(*out));
    if (!out)
        return NULL;
    for (size_t i = 0; i < state->count_len; ++i) {
        out[i].path = strdup(state->counts[i].path ? state->counts[i].path : "");
        out[i].count = state->counts[i].count;
        if (!out[i].path) {
            sonix_state_free_counts(out, i);
            return NULL;
        }
    }
    if (count_out)
        *count_out = state->count_len;
    return out;
}

void sonix_state_free_counts(sonix_playcount_t *counts, size_t count)
{
    if (!counts)
        return;
    for (size_t i = 0; i < count; ++i)
        free(counts[i].path);
    free(counts);
}

bool sonix_state_is_fav(const sonix_state_t *state, const char *path)
{
    if (!path)
        return false;
    for (size_t i = 0; i < state->fav_count; ++i) {
        if (!strcmp(state->favs[i], path))
            return true;
    }
    return false;
}

bool sonix_state_toggle_fav(sonix_state_t *state, const char *path)
{
    if (!path || !path[0])
        return false;
    for (size_t i = 0; i < state->fav_count; ++i) {
        if (!strcmp(state->favs[i], path)) {
            free(state->favs[i]);
            if (i + 1 < state->fav_count)
                memmove(&state->favs[i], &state->favs[i + 1],
                        (state->fav_count - i - 1) * sizeof(*state->favs));
            --state->fav_count;
            return false;
        }
    }
    if (state->fav_count == state->fav_cap) {
        size_t next = state->fav_cap ? state->fav_cap * 2 : 32;
        char **arr = realloc(state->favs, next * sizeof(*arr));
        if (!arr)
            return false;
        state->favs = arr;
        state->fav_cap = next;
    }
    char *copy = strdup(path);
    if (!copy)
        return false;
    state->favs[state->fav_count++] = copy;
    return true;
}

unsigned sonix_state_get_playcount(const sonix_state_t *state, const char *path)
{
    if (!path)
        return 0;
    for (size_t i = 0; i < state->count_len; ++i) {
        if (!strcmp(state->counts[i].path, path))
            return state->counts[i].count;
    }
    return 0;
}

void sonix_state_inc_playcount(sonix_state_t *state, const char *path)
{
    if (!path || !path[0])
        return;
    for (size_t i = 0; i < state->count_len; ++i) {
        if (!strcmp(state->counts[i].path, path)) {
            ++state->counts[i].count;
            return;
        }
    }
    if (state->count_len == state->count_cap) {
        size_t next = state->count_cap ? state->count_cap * 2 : 32;
        sonix_playcount_t *arr = realloc(state->counts, next * sizeof(*arr));
        if (!arr)
            return;
        state->counts = arr;
        state->count_cap = next;
    }
    char *copy = strdup(path);
    if (!copy)
        return;
    state->counts[state->count_len++] = (sonix_playcount_t){copy, 1};
}

bool sonix_state_remove_playcount(sonix_state_t *state, const char *path)
{
    if (!state || !path || !path[0])
        return false;
    for (size_t i = 0; i < state->count_len; ++i) {
        if (!strcmp(state->counts[i].path, path)) {
            free(state->counts[i].path);
            memmove(&state->counts[i], &state->counts[i + 1],
                    (state->count_len - i - 1) * sizeof(*state->counts));
            --state->count_len;
            return true;
        }
    }
    return false;
}

void sonix_state_clear_playcounts(sonix_state_t *state)
{
    if (!state)
        return;
    for (size_t i = 0; i < state->count_len; ++i)
        free(state->counts[i].path);
    state->count_len = 0;
}

bool sonix_state_save_queue(const sonix_state_t *state, char *const *paths, size_t count)
{
    char db_path[320];
    if (!state || !state_db_path(state->dir, db_path, sizeof(db_path)))
        return false;
    return music_db_path_list_save(db_path, "queue", paths, count);
}

size_t sonix_state_load_queue(const sonix_state_t *state, char ***paths_out)
{
    if (paths_out)
        *paths_out = NULL;
    char db_path[320];
    if (!state || !state_db_path(state->dir, db_path, sizeof(db_path)) || !paths_out)
        return 0;
    return music_db_path_list_load(db_path, "queue", paths_out);
}

void sonix_state_free_queue(char **paths, size_t count)
{
    if (!paths)
        return;
    for (size_t i = 0; i < count; ++i)
        free(paths[i]);
    free(paths);
}
