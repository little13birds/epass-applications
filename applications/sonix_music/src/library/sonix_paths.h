#pragma once

#include "epass_paths.h"

#include <stdio.h>

/* Music runtime DBs live in the unified /sd/config/sonix_music directory so
 * /sd/music stays strictly media-only (zero dotfiles or databases).
 * Rebuildable library metadata/search cache and user state live in separate
 * SQLite files so index corruption/rebuild never wipes user settings,
 * favorites, play counts, or queue. */
#define SONIX_DATA_DIR EPASS_SD_CONFIG_DIR "/sonix_music"
#define SONIX_DB_FILENAME "library_cache.sqlite"
#define SONIX_USER_DB_FILENAME "user_state.sqlite"
#define SONIX_DB_PATH SONIX_DATA_DIR "/" SONIX_DB_FILENAME
#define SONIX_USER_DB_PATH SONIX_DATA_DIR "/" SONIX_USER_DB_FILENAME

static inline bool sonix_data_dir_path(char *out, size_t cap, bool create)
{
    return epass_config_dir("sonix_music", out, cap, create);
}

static inline bool sonix_db_path_for(const char *dir, char *out, size_t cap)
{
    int n;
    if (!out || cap == 0)
        return false;
    if (!dir || !dir[0])
        return epass_config_path("sonix_music", SONIX_DB_FILENAME, out, cap, false);
    n = snprintf(out, cap, "%s/%s", dir, SONIX_DB_FILENAME);
    return n > 0 && (size_t)n < cap;
}

static inline bool sonix_user_db_path_for(const char *dir, char *out, size_t cap)
{
    int n;
    if (!out || cap == 0)
        return false;
    if (!dir || !dir[0])
        return epass_config_path("sonix_music", SONIX_USER_DB_FILENAME, out, cap, false);
    n = snprintf(out, cap, "%s/%s", dir, SONIX_USER_DB_FILENAME);
    return n > 0 && (size_t)n < cap;
}
