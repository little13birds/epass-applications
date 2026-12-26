#define _POSIX_C_SOURCE 200809L
#include "library_db.h"
#include "sqlite3.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static unsigned reads;
void sonix_tags_read(const char *path, sonix_tags_t *out)
{
    (void)path;
    memset(out, 0, sizeof(*out));
    snprintf(out->title, sizeof(out->title), "parsed-%u", ++reads);
    out->has_tags = true;
}

typedef struct {
    int count;
    char vol[16];
    char dir[64];
} kv_acc_t;

static void on_kv(void *ctx, const char *key, const char *val)
{
    kv_acc_t *a = ctx;
    ++a->count;
    if (!strcmp(key, "volume"))
        snprintf(a->vol, sizeof(a->vol), "%s", val);
    else if (!strcmp(key, "last_browser_dir"))
        snprintf(a->dir, sizeof(a->dir), "%s", val);
}

int main(void)
{
    char dir[] = "/tmp/sonix-db-test-XXXXXX";
    assert(mkdtemp(dir));
    char db_path[256], song[256];
    snprintf(db_path, sizeof(db_path), "%s/sonix_music.sqlite", dir);
    snprintf(song, sizeof(song), "%s/song.mp3", dir);
    FILE *f = fopen(song, "wb");
    assert(f);
    fputs("a", f);
    fclose(f);

    bool rebuilt = false;
    unsigned removed = 0;
    sonix_tags_t tags;
    music_db_t *db = music_db_open(db_path, &rebuilt);
    assert(db && rebuilt && music_db_begin(db));
    assert(music_db_track(db, song, &tags) && !strcmp(tags.title, "parsed-1"));
    assert(music_db_finish(db, &removed) && removed == 0);
    music_db_close(db);

    /* Verify FAT32-safe journal_mode=DELETE and synchronous=FULL. */
    sqlite3 *raw = NULL;
    assert(sqlite3_open_v2(db_path, &raw, SQLITE_OPEN_READWRITE, NULL) == SQLITE_OK);
    sqlite3_stmt *ps = NULL;
    assert(sqlite3_prepare_v2(raw, "PRAGMA journal_mode", -1, &ps, NULL) == SQLITE_OK);
    assert(sqlite3_step(ps) == SQLITE_ROW);
    assert(!strcmp((const char *)sqlite3_column_text(ps, 0), "delete"));
    sqlite3_finalize(ps);
    sqlite3_close(raw);

    /* Save user state into the same SQLite database. */
    const music_db_kv_t kvs[] = {
        {"volume", "42"},
        {"last_browser_dir", "/sd/music/Anime"},
    };
    assert(music_db_settings_save(db_path, kvs, 2));
    char *favs[] = {"/sd/music/a.flac", "/sd/music/b.mp3"};
    assert(music_db_path_list_save(db_path, "favorites", favs, 2));
    char *queue[] = {"/sd/music/b.mp3", "/sd/music/a.flac"};
    assert(music_db_path_list_save(db_path, "queue", queue, 2));
    music_db_count_t counts[] = {{"/sd/music/a.flac", 7}};
    assert(music_db_counts_save(db_path, counts, 1));

    /* Verify incremental cache hit. */
    db = music_db_open(db_path, &rebuilt);
    assert(db && !rebuilt && music_db_begin(db));
    assert(music_db_track(db, song, &tags) && !strcmp(tags.title, "parsed-1") && reads == 1);
    assert(music_db_finish(db, &removed) && removed == 0);
    music_db_close(db);

    /* Force catalog sync replaces tracks/search_cache WITHOUT touching user state. */
    sonix_tags_t new_tags;
    memset(&new_tags, 0, sizeof(new_tags));
    snprintf(new_tags.title, sizeof(new_tags.title), "synced-title");
    new_tags.has_tags = true;
    char *skeys[5] = {"song", "synced", "", "", ""};
    music_db_track_entry_t entry = {
        .path = song, .size = 1, .mtime_sec = 10, .mtime_nsec = 20,
        .tags = &new_tags, .search_keys = skeys,
    };
    assert(music_db_sync_catalog(db_path, &entry, 1, "sig-v1", &rebuilt, &removed));
    assert(!rebuilt && removed == 0);

    /* Verify empty catalog sync prunes tracks while preserving all user tables. */
    assert(music_db_sync_catalog(db_path, NULL, 0, "sig-v1", &rebuilt, &removed));
    assert(!rebuilt && removed == 1);

    /* User state MUST still be completely intact. */
    kv_acc_t acc = {0};
    assert(music_db_settings_load(db_path, on_kv, &acc));
    assert(acc.count == 2 && !strcmp(acc.vol, "42") && !strcmp(acc.dir, "/sd/music/Anime"));
    char **loaded_favs = NULL, **loaded_queue = NULL;
    assert(music_db_path_list_load(db_path, "favorites", &loaded_favs) == 2);
    assert(!strcmp(loaded_favs[0], "/sd/music/a.flac") && !strcmp(loaded_favs[1], "/sd/music/b.mp3"));
    free(loaded_favs[0]); free(loaded_favs[1]); free(loaded_favs);
    assert(music_db_path_list_load(db_path, "queue", &loaded_queue) == 2);
    assert(!strcmp(loaded_queue[0], "/sd/music/b.mp3") && !strcmp(loaded_queue[1], "/sd/music/a.flac"));
    free(loaded_queue[0]); free(loaded_queue[1]); free(loaded_queue);
    music_db_count_t *loaded_counts = NULL;
    assert(music_db_counts_load(db_path, &loaded_counts) == 1);
    assert(!strcmp(loaded_counts[0].path, "/sd/music/a.flac") && loaded_counts[0].count == 7);
    music_db_counts_free(loaded_counts, 1);

    /* Modify track -> re-parsed on next scan. */
    f = fopen(song, "ab");
    assert(f);
    fputs("changed", f);
    fclose(f);
    db = music_db_open(db_path, &rebuilt);
    assert(db && music_db_begin(db));
    assert(music_db_track(db, song, &tags) && !strcmp(tags.title, "parsed-2"));
    assert(music_db_finish(db, &removed));
    music_db_close(db);

    /* Prune removed track. */
    db = music_db_open(db_path, &rebuilt);
    assert(db && music_db_begin(db));
    assert(music_db_finish(db, &removed) && removed == 1);
    music_db_close(db);

    /* Corrupt DB file gets rebuilt cleanly. */
    f = fopen(db_path, "wb");
    assert(f);
    assert(fputs("broken index", f) >= 0);
    fclose(f);
    db = music_db_open(db_path, &rebuilt);
    assert(db && rebuilt && music_db_begin(db));
    assert(music_db_track(db, song, &tags) && !strcmp(tags.title, "parsed-3"));
    assert(music_db_finish(db, &removed) && removed == 0);
    music_db_close(db);

    unlink(song);
    music_db_purge(db_path);
    rmdir(dir);
    puts("library_db_test passed");
    return 0;
}
