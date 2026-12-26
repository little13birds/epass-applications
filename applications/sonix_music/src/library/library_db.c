#define _POSIX_C_SOURCE 200809L
#include "library_db.h"
#include "epass_cue.h"
#include "epass_paths.h"
#include "sqlite3.h"

#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

struct music_db {
    sqlite3 *conn;
    sqlite3_stmt *lookup, *put, *mark, *s_get, *s_put, *s_del;
    sqlite3_int64 generation;
    bool readonly;
};

static pthread_mutex_t db_mu = PTHREAD_MUTEX_INITIALIZER;
static _Thread_local char last_error[160];

const char *music_db_error(void)
{
    return last_error;
}

static void sqlite_error(const char *step, sqlite3 *conn)
{
    int code = conn ? sqlite3_extended_errcode(conn) : SQLITE_CANTOPEN;
    snprintf(last_error, sizeof(last_error), "%s: %d %s", step, code,
             conn ? sqlite3_errmsg(conn) : "no database handle");
    fprintf(stderr, "[sonix_db] %s\n", last_error);
}

static bool is_corrupt_rc(int rc)
{
    int base = rc & 0xff;
    return base == SQLITE_CORRUPT || base == SQLITE_NOTADB;
}

static bool exec_sql(sqlite3 *db, const char *sql)
{
    if (sqlite3_exec(db, sql, NULL, NULL, NULL) == SQLITE_OK)
        return true;
    sqlite_error(sql, db);
    return false;
}

static bool ensure_pragmas(sqlite3 *conn)
{
    /* FAT32-safe durability: rollback journal in DELETE mode with FULL sync.
     * Avoid WAL (uses mmap -shm) and avoid MEMORY journal on removable SD. */
    return exec_sql(conn,
                    "PRAGMA busy_timeout=5000; PRAGMA journal_mode=DELETE; "
                    "PRAGMA temp_store=MEMORY; PRAGMA synchronous=FULL;") &&
           sqlite3_db_readonly(conn, "main") == 0;
}

static bool ensure_catalog_schema(sqlite3 *conn)
{
    return ensure_pragmas(conn) &&
           exec_sql(conn,
               "CREATE TABLE IF NOT EXISTS tracks("
               "path TEXT PRIMARY KEY,size INTEGER NOT NULL,mtime_sec INTEGER NOT NULL,"
               "mtime_nsec INTEGER NOT NULL,title TEXT,artist TEXT,album TEXT,"
               "album_artist TEXT,genre TEXT,year INTEGER,track_no INTEGER,disc_no INTEGER,"
               "rg_gain REAL,rg_peak REAL,has_rg INTEGER,has_tags INTEGER,seen INTEGER NOT NULL);") &&
           exec_sql(conn, "CREATE INDEX IF NOT EXISTS tracks_album ON tracks(album);") &&
           exec_sql(conn, "CREATE INDEX IF NOT EXISTS tracks_artist ON tracks(artist);") &&
           exec_sql(conn, "CREATE INDEX IF NOT EXISTS tracks_album_artist ON tracks(album_artist);") &&
           exec_sql(conn, "CREATE INDEX IF NOT EXISTS tracks_genre ON tracks(genre);") &&
           exec_sql(conn, "CREATE INDEX IF NOT EXISTS tracks_year ON tracks(year);") &&
           exec_sql(conn, "CREATE INDEX IF NOT EXISTS tracks_title ON tracks(title);") &&
           exec_sql(conn,
               "CREATE TABLE IF NOT EXISTS search_cache("
               "path TEXT PRIMARY KEY,dict_sig TEXT NOT NULL,"
               "k_path TEXT NOT NULL,k_title TEXT NOT NULL,k_artist TEXT NOT NULL,"
               "k_album TEXT NOT NULL,k_genre TEXT NOT NULL);");
}

static bool ensure_user_schema(sqlite3 *conn)
{
    return ensure_pragmas(conn) &&
           exec_sql(conn,
               "CREATE TABLE IF NOT EXISTS settings("
               "key TEXT PRIMARY KEY,value TEXT NOT NULL);") &&
           exec_sql(conn,
               "CREATE TABLE IF NOT EXISTS favorites("
               "pos INTEGER PRIMARY KEY,path TEXT NOT NULL UNIQUE);") &&
           exec_sql(conn,
               "CREATE TABLE IF NOT EXISTS play_counts("
               "path TEXT PRIMARY KEY,count INTEGER NOT NULL);") &&
           exec_sql(conn,
               "CREATE TABLE IF NOT EXISTS queue("
               "pos INTEGER PRIMARY KEY,path TEXT NOT NULL);");
}

static bool prepare_catalog_stmts(music_db_t *db)
{
    return sqlite3_prepare_v2(db->conn,
               "SELECT size,mtime_sec,mtime_nsec,title,artist,album,album_artist,genre,"
               "year,track_no,disc_no,rg_gain,rg_peak,has_rg,has_tags FROM tracks WHERE path=?1",
               -1, &db->lookup, NULL) == SQLITE_OK &&
           sqlite3_prepare_v2(db->conn,
               "INSERT OR REPLACE INTO tracks VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9,"
               "?10,?11,?12,?13,?14,?15,?16,?17)",
               -1, &db->put, NULL) == SQLITE_OK &&
           sqlite3_prepare_v2(db->conn,
               "UPDATE tracks SET seen=?2 WHERE path=?1", -1, &db->mark, NULL) == SQLITE_OK &&
           sqlite3_prepare_v2(db->conn,
               "SELECT k_path,k_title,k_artist,k_album,k_genre FROM search_cache "
               "WHERE path=?1 AND dict_sig=?2",
               -1, &db->s_get, NULL) == SQLITE_OK &&
           sqlite3_prepare_v2(db->conn,
               "INSERT OR REPLACE INTO search_cache VALUES(?1,?2,?3,?4,?5,?6,?7)",
               -1, &db->s_put, NULL) == SQLITE_OK &&
           sqlite3_prepare_v2(db->conn,
               "DELETE FROM search_cache WHERE path=?1",
               -1, &db->s_del, NULL) == SQLITE_OK;
}

void music_db_purge(const char *path)
{
    if (!path || !path[0])
        return;
    static const char *const suffixes[] = { "", "-journal", "-wal", "-shm" };
    char side[640];
    for (size_t i = 0; i < sizeof(suffixes) / sizeof(suffixes[0]); ++i) {
        snprintf(side, sizeof(side), "%.600s%s", path, suffixes[i]);
        (void)remove(side);
    }
}

static bool open_rw_conn(const char *path, sqlite3 **out_conn, int *err_out)
{
    int rc = sqlite3_open_v2(path, out_conn,
                             SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, NULL);
    if (err_out)
        *err_out = rc;
    if (rc == SQLITE_OK && *out_conn && sqlite3_db_readonly(*out_conn, "main") == 0)
        return true;
    sqlite_error("open", *out_conn);
    if (*out_conn) {
        if (err_out && rc == SQLITE_OK)
            *err_out = SQLITE_READONLY;
        sqlite3_close(*out_conn);
        *out_conn = NULL;
    }
    return false;
}

static bool check_and_open_rw_ex(const char *path, sqlite3 **out_conn, bool *rebuilt, bool user_db)
{
    struct stat prior;
    bool existed = stat(path, &prior) == 0;
    if (rebuilt)
        *rebuilt = !existed;
    if (!epass_ensure_parent_dir(path)) {
        snprintf(last_error, sizeof(last_error), "mkdir parent failed: %d", errno);
        return false;
    }
    int open_rc = SQLITE_OK;
    if (!open_rw_conn(path, out_conn, &open_rc)) {
        /* Only purge on definite DB corruption, never on BUSY/ROFS/transient errors. */
        if (existed && is_corrupt_rc(open_rc)) {
            music_db_purge(path);
            if (!open_rw_conn(path, out_conn, &open_rc))
                return false;
            if (rebuilt)
                *rebuilt = true;
            last_error[0] = '\0';
        } else {
            return false;
        }
    }
    sqlite3_stmt *check = NULL;
    int check_rc = sqlite3_prepare_v2(*out_conn, "PRAGMA quick_check", -1, &check, NULL);
    if (check_rc == SQLITE_OK)
        check_rc = sqlite3_step(check);
    bool healthy = check_rc == SQLITE_ROW && sqlite3_column_text(check, 0) &&
                   !strcmp((const char *)sqlite3_column_text(check, 0), "ok");
    bool corrupt = is_corrupt_rc(check_rc) || (check_rc == SQLITE_ROW && !healthy);
    if (!healthy)
        sqlite_error("quick_check", *out_conn);
    sqlite3_finalize(check);
    if (!healthy) {
        sqlite3_close(*out_conn);
        *out_conn = NULL;
        if (!corrupt)
            return false;
        music_db_purge(path);
        if (!open_rw_conn(path, out_conn, &open_rc))
            return false;
        if (rebuilt)
            *rebuilt = true;
        last_error[0] = '\0';
    }
    bool (*schema_fn)(sqlite3 *) = user_db ? ensure_user_schema : ensure_catalog_schema;
    if (!schema_fn(*out_conn)) {
        int err = sqlite3_errcode(*out_conn);
        sqlite3_close(*out_conn);
        *out_conn = NULL;
        if (existed && is_corrupt_rc(err)) {
            music_db_purge(path);
            if (!open_rw_conn(path, out_conn, &open_rc) || !schema_fn(*out_conn)) {
                if (*out_conn) {
                    sqlite3_close(*out_conn);
                    *out_conn = NULL;
                }
                return false;
            }
            if (rebuilt)
                *rebuilt = true;
            last_error[0] = '\0';
        } else {
            return false;
        }
    }
    return true;
}

static bool check_and_open_rw(const char *path, sqlite3 **out_conn, bool *rebuilt)
{
    return check_and_open_rw_ex(path, out_conn, rebuilt, false);
}

static bool check_and_open_user_rw(const char *path, sqlite3 **out_conn, bool *rebuilt)
{
    return check_and_open_rw_ex(path, out_conn, rebuilt, true);
}

music_db_t *music_db_open(const char *path, bool *rebuilt)
{
    last_error[0] = '\0';
    if (rebuilt)
        *rebuilt = false;
    if (!path || !path[0])
        return NULL;
    music_db_t *db = calloc(1, sizeof(*db));
    if (!db)
        return NULL;
    pthread_mutex_lock(&db_mu);
    bool opened = check_and_open_rw(path, &db->conn, rebuilt);
    pthread_mutex_unlock(&db_mu);
    if (!opened || !prepare_catalog_stmts(db)) {
        if (opened && !last_error[0])
            sqlite_error("prepare", db->conn);
        music_db_close(db);
        return NULL;
    }
    db->generation = 1;
    return db;
}

music_db_t *music_db_open_readonly(const char *path)
{
    last_error[0] = '\0';
    if (!path || !path[0])
        return NULL;
    music_db_t *db = calloc(1, sizeof(*db));
    if (!db)
        return NULL;
    if (sqlite3_open_v2(path, &db->conn, SQLITE_OPEN_READONLY, NULL) != SQLITE_OK || !db->conn) {
        music_db_close(db);
        return NULL;
    }
    (void)sqlite3_exec(db->conn, "PRAGMA busy_timeout=1500;", NULL, NULL, NULL);
    db->readonly = true;
    /* Read-only lookups only need lookup and s_get; missing tables fail softly. */
    (void)sqlite3_prepare_v2(db->conn,
        "SELECT size,mtime_sec,mtime_nsec,title,artist,album,album_artist,genre,"
        "year,track_no,disc_no,rg_gain,rg_peak,has_rg,has_tags FROM tracks WHERE path=?1",
        -1, &db->lookup, NULL);
    (void)sqlite3_prepare_v2(db->conn,
        "SELECT k_path,k_title,k_artist,k_album,k_genre FROM search_cache "
        "WHERE path=?1 AND dict_sig=?2",
        -1, &db->s_get, NULL);
    if (!db->lookup) {
        music_db_close(db);
        return NULL;
    }
    return db;
}

bool music_db_begin(music_db_t *db)
{
    return db && !db->readonly && exec_sql(db->conn, "BEGIN IMMEDIATE") &&
           exec_sql(db->conn, "UPDATE tracks SET seen=0");
}

static bool stat_track_identity(const char *path, int64_t *size_out,
                                int64_t *sec_out, int64_t *nsec_out)
{
    struct stat st;
    char cue_path[1024], media[1024];
    unsigned cue_number;
    bool virtual_track = epass_cue_ref_id(path, cue_path, sizeof cue_path, &cue_number);
    if (!path || !epass_cue_ref_media(path, media, sizeof media) ||
        stat(media, &st) != 0 || !S_ISREG(st.st_mode))
        return false;
    if (virtual_track) {
        struct stat cs;
        if (stat(cue_path, &cs) != 0 || !S_ISREG(cs.st_mode))
            return false;
        /* The CUE metadata owns title/artist and segment boundaries. */
        if (cs.st_mtim.tv_sec > st.st_mtim.tv_sec ||
            (cs.st_mtim.tv_sec == st.st_mtim.tv_sec && cs.st_mtim.tv_nsec > st.st_mtim.tv_nsec))
            st.st_mtim = cs.st_mtim;
        st.st_size ^= cs.st_size;
    }
    if (size_out)
        *size_out = (int64_t)st.st_size;
    if (sec_out)
        *sec_out = (int64_t)st.st_mtim.tv_sec;
    if (nsec_out)
        *nsec_out = (int64_t)st.st_mtim.tv_nsec;
    return true;
}

static void get_tags(sqlite3_stmt *s, sonix_tags_t *t)
{
    memset(t, 0, sizeof(*t));
    char *fields[] = {t->title, t->artist, t->album, t->album_artist, t->genre};
    size_t sizes[] = {sizeof(t->title), sizeof(t->artist), sizeof(t->album),
                      sizeof(t->album_artist), sizeof(t->genre)};
    for (int i = 0; i < 5; ++i) {
        const unsigned char *v = sqlite3_column_text(s, i + 3);
        snprintf(fields[i], sizes[i], "%s", v ? (const char *)v : "");
    }
    t->year = sqlite3_column_int(s, 8);
    t->track_number = sqlite3_column_int(s, 9);
    t->disc_number = sqlite3_column_int(s, 10);
    t->rg_gain_db = (float)sqlite3_column_double(s, 11);
    t->rg_peak = (float)sqlite3_column_double(s, 12);
    t->has_rg = sqlite3_column_int(s, 13) != 0;
    t->has_tags = sqlite3_column_int(s, 14) != 0;
}

bool music_db_exists_populated(const char *path)
{
    if (!path || !path[0])
        return false;
    sqlite3 *conn = NULL;
    if (sqlite3_open_v2(path, &conn, SQLITE_OPEN_READONLY, NULL) != SQLITE_OK) {
        if (conn)
            sqlite3_close(conn);
        return false;
    }
    sqlite3_stmt *stmt = NULL;
    bool has_rows = sqlite3_prepare_v2(conn, "SELECT 1 FROM tracks LIMIT 1", -1, &stmt, NULL) == SQLITE_OK &&
                    sqlite3_step(stmt) == SQLITE_ROW;
    if (stmt)
        sqlite3_finalize(stmt);
    sqlite3_close(conn);
    return has_rows;
}

size_t music_db_track_count(music_db_t *db)
{
    if (!db || !db->conn)
        return 0;
    sqlite3_stmt *stmt = NULL;
    size_t count = 0;
    if (sqlite3_prepare_v2(db->conn, "SELECT COUNT(*) FROM tracks", -1, &stmt, NULL) == SQLITE_OK &&
        sqlite3_step(stmt) == SQLITE_ROW) {
        sqlite3_int64 n = sqlite3_column_int64(stmt, 0);
        if (n > 0)
            count = (size_t)n;
    }
    sqlite3_finalize(stmt);
    return count;
}

bool music_db_catalog_load(const char *db_path,
                           char ***tracks_out,
                           sonix_tags_t **tags_out,
                           char ***search_keys_out,
                           size_t scopes,
                           size_t *count_out)
{
    if (tracks_out) *tracks_out = NULL;
    if (tags_out) *tags_out = NULL;
    if (search_keys_out) *search_keys_out = NULL;
    if (count_out) *count_out = 0;
    if (!db_path || !db_path[0] || !tracks_out || !tags_out || !search_keys_out || !count_out || scopes == 0)
        return false;

    pthread_mutex_lock(&db_mu);
    sqlite3 *conn = NULL;
    bool ok = false;
    char **tracks = NULL;
    sonix_tags_t *tags = NULL;
    char **skeys = NULL;
    size_t count = 0, cap = 0;

    if (sqlite3_open_v2(db_path, &conn, SQLITE_OPEN_READONLY, NULL) == SQLITE_OK && conn) {
        (void)sqlite3_exec(conn, "PRAGMA busy_timeout=1500;", NULL, NULL, NULL);
        sqlite3_stmt *stmt = NULL;
        const char *sql =
            "SELECT t.path, IFNULL(t.title,''), IFNULL(t.artist,''), IFNULL(t.album,''), "
            "IFNULL(t.album_artist,''), IFNULL(t.genre,''), IFNULL(t.year,0), "
            "IFNULL(t.track_no,0), IFNULL(t.disc_no,0), IFNULL(t.rg_gain,0), "
            "IFNULL(t.rg_peak,0), IFNULL(t.has_rg,0), IFNULL(t.has_tags,0), "
            "IFNULL(s.k_path,''), IFNULL(s.k_title,''), IFNULL(s.k_artist,''), "
            "IFNULL(s.k_album,''), IFNULL(s.k_genre,'') "
            "FROM tracks t LEFT JOIN search_cache s ON s.path = t.path "
            "ORDER BY t.path COLLATE NOCASE;";
        if (sqlite3_prepare_v2(conn, sql, -1, &stmt, NULL) == SQLITE_OK) {
            ok = true;
            while (sqlite3_step(stmt) == SQLITE_ROW) {
                const unsigned char *p = sqlite3_column_text(stmt, 0);
                if (!p || !p[0])
                    continue;
                if (count == cap) {
                    size_t next = cap ? cap * 2u : 64u;
                    char **nt = realloc(tracks, next * sizeof(*nt));
                    sonix_tags_t *ng = realloc(tags, next * sizeof(*ng));
                    char **ns = realloc(skeys, next * scopes * sizeof(*ns));
                    if (!nt || !ng || !ns) {
                        if (nt) tracks = nt;
                        if (ng) tags = ng;
                        if (ns) skeys = ns;
                        ok = false;
                        break;
                    }
                    tracks = nt;
                    tags = ng;
                    skeys = ns;
                    cap = next;
                }
                tracks[count] = strdup((const char *)p);
                if (!tracks[count]) {
                    ok = false;
                    break;
                }
                sonix_tags_t *t = &tags[count];
                memset(t, 0, sizeof(*t));
                char *fields[] = {t->title, t->artist, t->album, t->album_artist, t->genre};
                size_t sizes[] = {sizeof(t->title), sizeof(t->artist), sizeof(t->album),
                                  sizeof(t->album_artist), sizeof(t->genre)};
                for (int i = 0; i < 5; ++i) {
                    const unsigned char *v = sqlite3_column_text(stmt, i + 1);
                    snprintf(fields[i], sizes[i], "%s", v ? (const char *)v : "");
                }
                t->year = sqlite3_column_int(stmt, 6);
                t->track_number = sqlite3_column_int(stmt, 7);
                t->disc_number = sqlite3_column_int(stmt, 8);
                t->rg_gain_db = (float)sqlite3_column_double(stmt, 9);
                t->rg_peak = (float)sqlite3_column_double(stmt, 10);
                t->has_rg = sqlite3_column_int(stmt, 11) != 0;
                t->has_tags = sqlite3_column_int(stmt, 12) != 0;
                for (size_t s = 0; s < scopes; ++s) {
                    const unsigned char *kv = (s < 5u) ? sqlite3_column_text(stmt, 13 + (int)s) : NULL;
                    skeys[count * scopes + s] = strdup(kv ? (const char *)kv : "");
                }
                ++count;
            }
        }
        sqlite3_finalize(stmt);
    }
    if (conn)
        sqlite3_close(conn);
    pthread_mutex_unlock(&db_mu);

    if (!ok) {
        for (size_t i = 0; i < count; ++i)
            free(tracks[i]);
        for (size_t i = 0; i < count * scopes; ++i)
            free(skeys ? skeys[i] : NULL);
        free(tracks);
        free(tags);
        free(skeys);
        return false;
    }
    *tracks_out = tracks;
    *tags_out = tags;
    *search_keys_out = skeys;
    *count_out = count;
    return true;
}

bool music_db_lookup_cached(music_db_t *db, const char *path, sonix_tags_t *tags,
                            int64_t *size_out, int64_t *mtime_sec_out, int64_t *mtime_nsec_out,
                            bool *hit_out)
{
    int64_t sz = 0, sec = 0, nsec = 0;
    if (hit_out)
        *hit_out = false;
    if (!stat_track_identity(path, &sz, &sec, &nsec))
        return false;
    if (size_out)
        *size_out = sz;
    if (mtime_sec_out)
        *mtime_sec_out = sec;
    if (mtime_nsec_out)
        *mtime_nsec_out = nsec;
    if (!db || !db->lookup || !tags)
        return true;
    sqlite3_bind_text(db->lookup, 1, path, -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(db->lookup);
    bool cached = rc == SQLITE_ROW &&
                  sqlite3_column_int64(db->lookup, 0) == sz &&
                  sqlite3_column_int64(db->lookup, 1) == sec &&
                  sqlite3_column_int64(db->lookup, 2) == nsec;
    if (cached)
        get_tags(db->lookup, tags);
    sqlite3_reset(db->lookup);
    sqlite3_clear_bindings(db->lookup);
    if (hit_out)
        *hit_out = cached;
    return true;
}

bool music_db_track(music_db_t *db, const char *path, sonix_tags_t *tags)
{
    return music_db_track_ex(db, path, tags, false);
}

bool music_db_track_ex(music_db_t *db, const char *path, sonix_tags_t *tags, bool force_refresh)
{
    int64_t sz = 0, sec = 0, nsec = 0;
    if (!path || !tags || !stat_track_identity(path, &sz, &sec, &nsec))
        return false;
    if (!db || db->readonly) {
        sonix_tags_read(path, tags);
        return true;
    }
    bool cached = false;
    if (!force_refresh) {
        sqlite3_bind_text(db->lookup, 1, path, -1, SQLITE_TRANSIENT);
        int rc = sqlite3_step(db->lookup);
        cached = rc == SQLITE_ROW && sqlite3_column_int64(db->lookup, 0) == sz &&
                 sqlite3_column_int64(db->lookup, 1) == sec &&
                 sqlite3_column_int64(db->lookup, 2) == nsec;
        if (cached)
            get_tags(db->lookup, tags);
        if (rc != SQLITE_ROW && rc != SQLITE_DONE)
            sqlite_error("lookup", db->conn);
        sqlite3_reset(db->lookup);
        sqlite3_clear_bindings(db->lookup);
        if (rc != SQLITE_ROW && rc != SQLITE_DONE)
            return false;
    }
    if (cached) {
        sqlite3_bind_text(db->mark, 1, path, -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(db->mark, 2, db->generation);
        int rc = sqlite3_step(db->mark);
        if (rc != SQLITE_DONE)
            sqlite_error("mark", db->conn);
        sqlite3_reset(db->mark);
        sqlite3_clear_bindings(db->mark);
        return rc == SQLITE_DONE;
    }
    int rc;
    sonix_tags_read(path, tags);
    sqlite3_stmt *s = db->put;
    sqlite3_bind_text(s, 1, path, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(s, 2, sz);
    sqlite3_bind_int64(s, 3, sec);
    sqlite3_bind_int64(s, 4, nsec);
    const char *fields[] = {tags->title, tags->artist, tags->album,
                            tags->album_artist, tags->genre};
    for (int i = 0; i < 5; ++i)
        sqlite3_bind_text(s, i + 5, fields[i], -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(s, 10, tags->year);
    sqlite3_bind_int(s, 11, tags->track_number);
    sqlite3_bind_int(s, 12, tags->disc_number);
    sqlite3_bind_double(s, 13, tags->rg_gain_db);
    sqlite3_bind_double(s, 14, tags->rg_peak);
    sqlite3_bind_int(s, 15, tags->has_rg);
    sqlite3_bind_int(s, 16, tags->has_tags);
    sqlite3_bind_int64(s, 17, db->generation);
    rc = sqlite3_step(s);
    if (rc != SQLITE_DONE)
        sqlite_error("insert", db->conn);
    sqlite3_reset(s);
    sqlite3_clear_bindings(s);
    if (rc == SQLITE_DONE && db->s_del) {
        sqlite3_bind_text(db->s_del, 1, path, -1, SQLITE_TRANSIENT);
        (void)sqlite3_step(db->s_del);
        sqlite3_reset(db->s_del);
        sqlite3_clear_bindings(db->s_del);
    }
    return rc == SQLITE_DONE;
}

bool music_db_search_get(music_db_t *db, const char *path, const char *dict_sig,
                         char *keys_out[5])
{
    if (!db || !db->s_get || !path || !dict_sig || !keys_out)
        return false;
    for (int i = 0; i < 5; ++i)
        keys_out[i] = NULL;
    sqlite3_bind_text(db->s_get, 1, path, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(db->s_get, 2, dict_sig, -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(db->s_get);
    bool hit = (rc == SQLITE_ROW);
    if (hit) {
        for (int i = 0; i < 5; ++i) {
            const unsigned char *v = sqlite3_column_text(db->s_get, i);
            keys_out[i] = strdup(v ? (const char *)v : "");
            if (!keys_out[i]) {
                hit = false;
                break;
            }
        }
    }
    if (!hit) {
        for (int i = 0; i < 5; ++i) {
            free(keys_out[i]);
            keys_out[i] = NULL;
        }
    }
    sqlite3_reset(db->s_get);
    sqlite3_clear_bindings(db->s_get);
    return hit;
}

bool music_db_search_put(music_db_t *db, const char *path, const char *dict_sig,
                         char *const keys[5])
{
    if (!db || db->readonly || !db->s_put || !path || !dict_sig || !keys)
        return false;
    sqlite3_bind_text(db->s_put, 1, path, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(db->s_put, 2, dict_sig, -1, SQLITE_TRANSIENT);
    for (int i = 0; i < 5; ++i)
        sqlite3_bind_text(db->s_put, i + 3, keys[i] ? keys[i] : "", -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(db->s_put);
    sqlite3_reset(db->s_put);
    sqlite3_clear_bindings(db->s_put);
    return rc == SQLITE_DONE;
}

bool music_db_sync_catalog(const char *db_path,
                           const music_db_track_entry_t *entries,
                           size_t count,
                           const char *dict_sig,
                           bool *rebuilt_out,
                           unsigned *removed_out)
{
    if (rebuilt_out)
        *rebuilt_out = false;
    if (removed_out)
        *removed_out = 0;
    if (!db_path || !db_path[0])
        return false;
    pthread_mutex_lock(&db_mu);
    sqlite3 *conn = NULL;
    bool ok = check_and_open_rw(db_path, &conn, rebuilt_out);
    sqlite3_stmt *put = NULL, *s_put = NULL, *prune = NULL;
    bool in_tx = false;
    if (ok) {
        ok = exec_sql(conn, "BEGIN IMMEDIATE");
        in_tx = ok;
    }
    if (ok) {
        ok = exec_sql(conn, "UPDATE tracks SET seen=0") &&
             sqlite3_prepare_v2(conn,
                 "INSERT OR REPLACE INTO tracks VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9,"
                 "?10,?11,?12,?13,?14,?15,?16,1)",
                 -1, &put, NULL) == SQLITE_OK &&
             sqlite3_prepare_v2(conn,
                 "INSERT OR REPLACE INTO search_cache VALUES(?1,?2,?3,?4,?5,?6,?7)",
                 -1, &s_put, NULL) == SQLITE_OK;
        if (!ok && !last_error[0])
            sqlite_error("sync prepare", conn);
    }
    for (size_t i = 0; ok && i < count; ++i) {
        const music_db_track_entry_t *e = &entries[i];
        if (!e->path || !e->tags)
            continue;
        const sonix_tags_t *tags = e->tags;
        sqlite3_bind_text(put, 1, e->path, -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(put, 2, e->size);
        sqlite3_bind_int64(put, 3, e->mtime_sec);
        sqlite3_bind_int64(put, 4, e->mtime_nsec);
        const char *fields[] = {tags->title, tags->artist, tags->album,
                                tags->album_artist, tags->genre};
        for (int f = 0; f < 5; ++f)
            sqlite3_bind_text(put, f + 5, fields[f], -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(put, 10, tags->year);
        sqlite3_bind_int(put, 11, tags->track_number);
        sqlite3_bind_int(put, 12, tags->disc_number);
        sqlite3_bind_double(put, 13, tags->rg_gain_db);
        sqlite3_bind_double(put, 14, tags->rg_peak);
        sqlite3_bind_int(put, 15, tags->has_rg);
        sqlite3_bind_int(put, 16, tags->has_tags);
        if (sqlite3_step(put) != SQLITE_DONE) {
            sqlite_error("sync track", conn);
            ok = false;
            break;
        }
        sqlite3_reset(put);
        sqlite3_clear_bindings(put);
        if (dict_sig && e->search_keys) {
            sqlite3_bind_text(s_put, 1, e->path, -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(s_put, 2, dict_sig, -1, SQLITE_TRANSIENT);
            for (int s = 0; s < 5; ++s)
                sqlite3_bind_text(s_put, s + 3, e->search_keys[s] ? e->search_keys[s] : "",
                                  -1, SQLITE_TRANSIENT);
            if (sqlite3_step(s_put) != SQLITE_DONE) {
                sqlite_error("sync search_cache", conn);
                ok = false;
                break;
            }
            sqlite3_reset(s_put);
            sqlite3_clear_bindings(s_put);
        }
    }
    if (ok) {
        ok = sqlite3_prepare_v2(conn, "DELETE FROM tracks WHERE seen<>1", -1, &prune, NULL) == SQLITE_OK &&
             sqlite3_step(prune) == SQLITE_DONE;
        if (!ok)
            sqlite_error("sync prune", conn);
        else if (removed_out)
            *removed_out = (unsigned)sqlite3_changes(conn);
    }
    if (ok) {
        (void)sqlite3_exec(conn,
            "DELETE FROM search_cache WHERE path NOT IN (SELECT path FROM tracks)",
            NULL, NULL, NULL);
    }
    sqlite3_finalize(put);
    sqlite3_finalize(s_put);
    sqlite3_finalize(prune);
    if (in_tx) {
        bool ended = exec_sql(conn, ok ? "COMMIT" : "ROLLBACK");
        ok = ok && ended;
    }
    if (conn)
        sqlite3_close(conn);
    pthread_mutex_unlock(&db_mu);
    return ok;
}

bool music_db_finish(music_db_t *db, unsigned *removed)
{
    if (!db || db->readonly)
        return false;
    sqlite3_stmt *s = NULL;
    bool ok = sqlite3_prepare_v2(db->conn, "DELETE FROM tracks WHERE seen<>?1", -1, &s, NULL) == SQLITE_OK;
    if (!ok)
        sqlite_error("prune prepare", db->conn);
    if (ok) {
        sqlite3_bind_int64(s, 1, db->generation);
        ok = sqlite3_step(s) == SQLITE_DONE;
        if (!ok)
            sqlite_error("prune", db->conn);
    }
    if (removed)
        *removed = ok ? (unsigned)sqlite3_changes(db->conn) : 0;
    sqlite3_finalize(s);
    if (ok) {
        (void)sqlite3_exec(db->conn,
                           "DELETE FROM search_cache WHERE path NOT IN (SELECT path FROM tracks)",
                           NULL, NULL, NULL);
    }
    return exec_sql(db->conn, ok ? "COMMIT" : "ROLLBACK") && ok;
}

void music_db_close(music_db_t *db)
{
    if (!db)
        return;
    sqlite3_finalize(db->lookup);
    sqlite3_finalize(db->put);
    sqlite3_finalize(db->mark);
    sqlite3_finalize(db->s_get);
    sqlite3_finalize(db->s_put);
    sqlite3_finalize(db->s_del);
    if (db->conn) {
        if (!db->readonly)
            sqlite3_exec(db->conn, "ROLLBACK", NULL, NULL, NULL);
        sqlite3_close(db->conn);
    }
    free(db);
}

static bool valid_list_table(const char *table)
{
    return table && (!strcmp(table, "favorites") || !strcmp(table, "queue"));
}

bool music_db_settings_load(const char *db_path,
                            void (*cb)(void *ctx, const char *key, const char *val),
                            void *ctx)
{
    if (!db_path || !db_path[0] || !cb)
        return false;
    pthread_mutex_lock(&db_mu);
    sqlite3 *conn = NULL;
    bool ok = false;
    if (sqlite3_open_v2(db_path, &conn, SQLITE_OPEN_READONLY, NULL) == SQLITE_OK && conn) {
        (void)sqlite3_exec(conn, "PRAGMA busy_timeout=1500;", NULL, NULL, NULL);
        sqlite3_stmt *stmt = NULL;
        if (sqlite3_prepare_v2(conn, "SELECT key,value FROM settings", -1, &stmt, NULL) == SQLITE_OK) {
            while (sqlite3_step(stmt) == SQLITE_ROW) {
                const unsigned char *k = sqlite3_column_text(stmt, 0);
                const unsigned char *v = sqlite3_column_text(stmt, 1);
                if (k && v)
                    cb(ctx, (const char *)k, (const char *)v);
            }
            ok = true;
        }
        sqlite3_finalize(stmt);
    }
    if (conn)
        sqlite3_close(conn);
    pthread_mutex_unlock(&db_mu);
    return ok;
}

bool music_db_settings_save(const char *db_path, const music_db_kv_t *items, size_t count)
{
    if (!db_path || !db_path[0])
        return false;
    pthread_mutex_lock(&db_mu);
    sqlite3 *conn = NULL;
    bool ok = check_and_open_user_rw(db_path, &conn, NULL);
    bool in_tx = false;
    sqlite3_stmt *stmt = NULL;
    if (ok) {
        ok = exec_sql(conn, "BEGIN IMMEDIATE");
        in_tx = ok;
    }
    if (ok) {
        ok = sqlite3_prepare_v2(conn,
                 "INSERT OR REPLACE INTO settings(key,value) VALUES(?1,?2)",
                 -1, &stmt, NULL) == SQLITE_OK;
        if (!ok)
            sqlite_error("settings prepare", conn);
    }
    for (size_t i = 0; ok && i < count; ++i) {
        if (!items[i].key || !items[i].val)
            continue;
        sqlite3_bind_text(stmt, 1, items[i].key, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, items[i].val, -1, SQLITE_TRANSIENT);
        if (sqlite3_step(stmt) != SQLITE_DONE) {
            sqlite_error("settings put", conn);
            ok = false;
            break;
        }
        sqlite3_reset(stmt);
        sqlite3_clear_bindings(stmt);
    }
    sqlite3_finalize(stmt);
    if (in_tx) {
        bool ended = exec_sql(conn, ok ? "COMMIT" : "ROLLBACK");
        ok = ok && ended;
    }
    if (conn)
        sqlite3_close(conn);
    pthread_mutex_unlock(&db_mu);
    return ok;
}

size_t music_db_path_list_load(const char *db_path, const char *table, char ***paths_out)
{
    if (paths_out)
        *paths_out = NULL;
    if (!db_path || !db_path[0] || !valid_list_table(table) || !paths_out)
        return 0;
    char sql[96];
    snprintf(sql, sizeof(sql), "SELECT path FROM %s ORDER BY pos ASC", table);
    pthread_mutex_lock(&db_mu);
    sqlite3 *conn = NULL;
    char **arr = NULL;
    size_t count = 0, cap = 0;
    if (sqlite3_open_v2(db_path, &conn, SQLITE_OPEN_READONLY, NULL) == SQLITE_OK && conn) {
        (void)sqlite3_exec(conn, "PRAGMA busy_timeout=1500;", NULL, NULL, NULL);
        sqlite3_stmt *stmt = NULL;
        if (sqlite3_prepare_v2(conn, sql, -1, &stmt, NULL) == SQLITE_OK) {
            while (sqlite3_step(stmt) == SQLITE_ROW) {
                const unsigned char *p = sqlite3_column_text(stmt, 0);
                if (!p || !p[0])
                    continue;
                if (count == cap) {
                    size_t next = cap ? cap * 2 : 64;
                    char **grow = realloc(arr, next * sizeof(*grow));
                    if (!grow)
                        break;
                    arr = grow;
                    cap = next;
                }
                arr[count] = strdup((const char *)p);
                if (arr[count])
                    ++count;
            }
        }
        sqlite3_finalize(stmt);
    }
    if (conn)
        sqlite3_close(conn);
    pthread_mutex_unlock(&db_mu);
    *paths_out = arr;
    return count;
}

bool music_db_path_list_save(const char *db_path, const char *table,
                             char *const *paths, size_t count)
{
    if (!db_path || !db_path[0] || !valid_list_table(table))
        return false;
    char del_sql[96], ins_sql[128];
    snprintf(del_sql, sizeof(del_sql), "DELETE FROM %s", table);
    snprintf(ins_sql, sizeof(ins_sql),
             "INSERT OR IGNORE INTO %s(pos,path) VALUES(?1,?2)", table);
    pthread_mutex_lock(&db_mu);
    sqlite3 *conn = NULL;
    bool ok = check_and_open_user_rw(db_path, &conn, NULL);
    bool in_tx = false;
    sqlite3_stmt *stmt = NULL;
    if (ok) {
        ok = exec_sql(conn, "BEGIN IMMEDIATE");
        in_tx = ok;
    }
    if (ok)
        ok = exec_sql(conn, del_sql);
    if (ok) {
        ok = sqlite3_prepare_v2(conn, ins_sql, -1, &stmt, NULL) == SQLITE_OK;
        if (!ok)
            sqlite_error("list prepare", conn);
    }
    sqlite3_int64 pos = 0;
    for (size_t i = 0; ok && i < count; ++i) {
        if (!paths[i] || !paths[i][0])
            continue;
        sqlite3_bind_int64(stmt, 1, pos++);
        sqlite3_bind_text(stmt, 2, paths[i], -1, SQLITE_TRANSIENT);
        if (sqlite3_step(stmt) != SQLITE_DONE) {
            sqlite_error("list insert", conn);
            ok = false;
            break;
        }
        sqlite3_reset(stmt);
        sqlite3_clear_bindings(stmt);
    }
    sqlite3_finalize(stmt);
    if (in_tx) {
        bool ended = exec_sql(conn, ok ? "COMMIT" : "ROLLBACK");
        ok = ok && ended;
    }
    if (conn)
        sqlite3_close(conn);
    pthread_mutex_unlock(&db_mu);
    return ok;
}

size_t music_db_counts_load(const char *db_path, music_db_count_t **out)
{
    if (out)
        *out = NULL;
    if (!db_path || !db_path[0] || !out)
        return 0;
    pthread_mutex_lock(&db_mu);
    sqlite3 *conn = NULL;
    music_db_count_t *arr = NULL;
    size_t count = 0, cap = 0;
    if (sqlite3_open_v2(db_path, &conn, SQLITE_OPEN_READONLY, NULL) == SQLITE_OK && conn) {
        (void)sqlite3_exec(conn, "PRAGMA busy_timeout=1500;", NULL, NULL, NULL);
        sqlite3_stmt *stmt = NULL;
        if (sqlite3_prepare_v2(conn,
                "SELECT path,count FROM play_counts WHERE count>0", -1, &stmt, NULL) == SQLITE_OK) {
            while (sqlite3_step(stmt) == SQLITE_ROW) {
                const unsigned char *p = sqlite3_column_text(stmt, 0);
                sqlite3_int64 c = sqlite3_column_int64(stmt, 1);
                if (!p || !p[0] || c <= 0)
                    continue;
                if (count == cap) {
                    size_t next = cap ? cap * 2 : 32;
                    music_db_count_t *grow = realloc(arr, next * sizeof(*grow));
                    if (!grow)
                        break;
                    arr = grow;
                    cap = next;
                }
                char *copy = strdup((const char *)p);
                if (copy)
                    arr[count++] = (music_db_count_t){copy, (unsigned)c};
            }
        }
        sqlite3_finalize(stmt);
    }
    if (conn)
        sqlite3_close(conn);
    pthread_mutex_unlock(&db_mu);
    *out = arr;
    return count;
}

bool music_db_counts_save(const char *db_path, const music_db_count_t *items, size_t count)
{
    if (!db_path || !db_path[0])
        return false;
    pthread_mutex_lock(&db_mu);
    sqlite3 *conn = NULL;
    bool ok = check_and_open_user_rw(db_path, &conn, NULL);
    bool in_tx = false;
    sqlite3_stmt *stmt = NULL;
    if (ok) {
        ok = exec_sql(conn, "BEGIN IMMEDIATE");
        in_tx = ok;
    }
    if (ok)
        ok = exec_sql(conn, "DELETE FROM play_counts");
    if (ok) {
        ok = sqlite3_prepare_v2(conn,
                 "INSERT OR REPLACE INTO play_counts(path,count) VALUES(?1,?2)",
                 -1, &stmt, NULL) == SQLITE_OK;
        if (!ok)
            sqlite_error("counts prepare", conn);
    }
    for (size_t i = 0; ok && i < count; ++i) {
        if (!items[i].path || !items[i].path[0] || items[i].count == 0)
            continue;
        sqlite3_bind_text(stmt, 1, items[i].path, -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(stmt, 2, (sqlite3_int64)items[i].count);
        if (sqlite3_step(stmt) != SQLITE_DONE) {
            sqlite_error("counts insert", conn);
            ok = false;
            break;
        }
        sqlite3_reset(stmt);
        sqlite3_clear_bindings(stmt);
    }
    sqlite3_finalize(stmt);
    if (in_tx) {
        bool ended = exec_sql(conn, ok ? "COMMIT" : "ROLLBACK");
        ok = ok && ended;
    }
    if (conn)
        sqlite3_close(conn);
    pthread_mutex_unlock(&db_mu);
    return ok;
}

void music_db_counts_free(music_db_count_t *items, size_t count)
{
    if (!items)
        return;
    for (size_t i = 0; i < count; ++i)
        free(items[i].path);
    free(items);
}
