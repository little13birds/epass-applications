#ifndef EPASS_PATHS_H
#define EPASS_PATHS_H

/*
 * Unified SD-card path layout for ArkEPass-Rev.
 *
 * Separation contract:
 *   /sd/{wallpaper,music,video,ebook,picture,rom,recording}/  media only (no dotfiles)
 *   /sd/resources/{fonts,dicts}/                              read-only/user static assets
 *   /sd/config/<app>/                                         all runtime configs, DBs, caches
 *
 * Environment overrides for host tests and simulation:
 *   EPASS_CONFIG_ROOT     replaces /sd/config
 *   EPASS_RESOURCES_ROOT  replaces /sd/resources
 */

#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef EPASS_SD_ROOT
#define EPASS_SD_ROOT "/sd"
#endif

#ifndef EPASS_SD_RESOURCES_DIR
#define EPASS_SD_RESOURCES_DIR EPASS_SD_ROOT "/resources"
#endif

#ifndef EPASS_SD_FONTS_DIR
#define EPASS_SD_FONTS_DIR EPASS_SD_RESOURCES_DIR "/fonts"
#endif

#ifndef EPASS_SD_DICTS_DIR
#define EPASS_SD_DICTS_DIR EPASS_SD_RESOURCES_DIR "/dicts"
#endif

#ifndef EPASS_SD_CONFIG_DIR
#define EPASS_SD_CONFIG_DIR EPASS_SD_ROOT "/config"
#endif

static inline const char *epass_config_root(void)
{
    const char *env = getenv("EPASS_CONFIG_ROOT");
    return (env && env[0]) ? env : EPASS_SD_CONFIG_DIR;
}

static inline const char *epass_resources_root(void)
{
    const char *env = getenv("EPASS_RESOURCES_ROOT");
    return (env && env[0]) ? env : EPASS_SD_RESOURCES_DIR;
}

static inline bool epass_is_dir(const char *path)
{
    struct stat st;
    return path && path[0] && stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static inline bool epass_mkdir_p(const char *path)
{
    char buf[768];
    size_t len;
    if (!path || !path[0])
        return false;
    len = strlen(path);
    if (len >= sizeof(buf))
        return false;
    memcpy(buf, path, len + 1u);
    while (len > 1u && buf[len - 1u] == '/')
        buf[--len] = '\0';
    if (epass_is_dir(buf))
        return true;
    for (char *p = buf + 1; *p; ++p) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(buf, 0755) != 0 && errno != EEXIST)
                return false;
            *p = '/';
        }
    }
    if (mkdir(buf, 0755) != 0 && errno != EEXIST)
        return false;
    return epass_is_dir(buf);
}

static inline bool epass_ensure_parent_dir(const char *file_path)
{
    char buf[768];
    size_t len;
    char *slash;
    if (!file_path || !file_path[0])
        return false;
    len = strlen(file_path);
    if (len >= sizeof(buf))
        return false;
    memcpy(buf, file_path, len + 1u);
    slash = strrchr(buf, '/');
    if (!slash)
        return true;
    if (slash == buf)
        return true;
    *slash = '\0';
    return epass_mkdir_p(buf);
}

static inline bool epass_paths_safe_app(const char *app)
{
    if (!app || !app[0] || strcmp(app, ".") == 0 || strcmp(app, "..") == 0)
        return false;
    for (const unsigned char *p = (const unsigned char *)app; *p; ++p) {
        if (*p < 0x20u || *p == '/' || *p == '\\' || *p == ':')
            return false;
    }
    return true;
}

static inline bool epass_paths_safe_rel(const char *rel)
{
    const char *seg;
    if (!rel || !rel[0] || rel[0] == '/')
        return false;
    seg = rel;
    for (;;) {
        const char *slash = strchr(seg, '/');
        size_t len = slash ? (size_t)(slash - seg) : strlen(seg);
        if (!len || (len == 1u && seg[0] == '.') ||
            (len == 2u && seg[0] == '.' && seg[1] == '.'))
            return false;
        if (!slash)
            break;
        seg = slash + 1;
    }
    for (const unsigned char *p = (const unsigned char *)rel; *p; ++p) {
        if (*p < 0x20u || *p == '\\' || *p == ':')
            return false;
    }
    return true;
}

static inline bool epass_paths_join_root(const char *root, const char *sub,
                                         char *out, size_t cap)
{
    size_t rlen;
    int n;
    if (!root || !root[0] || !sub || !sub[0] || !out || cap == 0)
        return false;
    rlen = strlen(root);
    while (rlen > 1u && root[rlen - 1u] == '/')
        --rlen;
    if (rlen == 1u && root[0] == '/')
        n = snprintf(out, cap, "/%s", sub);
    else
        n = snprintf(out, cap, "%.*s/%s", (int)rlen, root, sub);
    return n > 0 && (size_t)n < cap;
}

static inline bool epass_config_dir(const char *app, char *out, size_t cap, bool create)
{
    if (!epass_paths_safe_app(app))
        return false;
    if (!epass_paths_join_root(epass_config_root(), app, out, cap))
        return false;
    if (create && !epass_mkdir_p(out))
        return false;
    return true;
}

static inline bool epass_config_path(const char *app, const char *rel,
                                     char *out, size_t cap, bool create_parent)
{
    char dir[768];
    int n;
    if (!epass_paths_safe_rel(rel))
        return false;
    if (!epass_config_dir(app, dir, sizeof(dir), false))
        return false;
    n = snprintf(out, cap, "%s/%s", dir, rel);
    if (n <= 0 || (size_t)n >= cap)
        return false;
    if (create_parent && !epass_ensure_parent_dir(out))
        return false;
    return true;
}

static inline bool epass_resources_path(const char *rel, char *out, size_t cap)
{
    if (!epass_paths_safe_rel(rel))
        return false;
    return epass_paths_join_root(epass_resources_root(), rel, out, cap);
}

#ifdef __cplusplus
}
#endif

#endif /* EPASS_PATHS_H */
