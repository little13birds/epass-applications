#pragma once

#include "tags.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct music_db music_db_t;

typedef struct {
    const char *key;
    const char *val;
} music_db_kv_t;

typedef struct {
    char *path;
    unsigned count;
} music_db_count_t;

typedef struct {
    const char *path;
    int64_t size;
    int64_t mtime_sec;
    int64_t mtime_nsec;
    const sonix_tags_t *tags;
    char *const *search_keys;
} music_db_track_entry_t;

bool music_db_exists_populated(const char *path);
size_t music_db_track_count(music_db_t *db);
bool music_db_catalog_load(const char *db_path,
                           char ***tracks_out,
                           sonix_tags_t **tags_out,
                           char ***search_keys_out,
                           size_t scopes,
                           size_t *count_out);
music_db_t *music_db_open(const char *path, bool *rebuilt);
music_db_t *music_db_open_readonly(const char *path);
bool music_db_begin(music_db_t *db);
bool music_db_track(music_db_t *db, const char *path, sonix_tags_t *tags);
bool music_db_track_ex(music_db_t *db, const char *path, sonix_tags_t *tags, bool force_refresh);
bool music_db_lookup_cached(music_db_t *db, const char *path, sonix_tags_t *tags,
                            int64_t *size_out, int64_t *mtime_sec_out, int64_t *mtime_nsec_out,
                            bool *hit_out);
bool music_db_search_get(music_db_t *db, const char *path, const char *dict_sig,
                         char *keys_out[5]);
bool music_db_search_put(music_db_t *db, const char *path, const char *dict_sig,
                         char *const keys[5]);
bool music_db_sync_catalog(const char *db_path,
                           const music_db_track_entry_t *entries,
                           size_t count,
                           const char *dict_sig,
                           bool *rebuilt_out,
                           unsigned *removed_out);
bool music_db_finish(music_db_t *db, unsigned *removed);
void music_db_close(music_db_t *db);
void music_db_purge(const char *path);
const char *music_db_error(void);

/* User state tables inside the same SQLite database (preserved across rescans). */
bool music_db_settings_load(const char *db_path,
                            void (*cb)(void *ctx, const char *key, const char *val),
                            void *ctx);
bool music_db_settings_save(const char *db_path, const music_db_kv_t *items, size_t count);
size_t music_db_path_list_load(const char *db_path, const char *table, char ***paths_out);
bool music_db_path_list_save(const char *db_path, const char *table,
                             char *const *paths, size_t count);
size_t music_db_counts_load(const char *db_path, music_db_count_t **out);
bool music_db_counts_save(const char *db_path, const music_db_count_t *items, size_t count);
void music_db_counts_free(music_db_count_t *items, size_t count);
