#include "gallery.h"

#include <ctype.h>
#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static const char *extensions[] = {".jpg", ".jpeg", ".png", ".bmp", ".gif"};
#define EXTENSION_COUNT (sizeof(extensions) / sizeof(extensions[0]))

static const char *path_extension(const char *path)
{
    const char *base = strrchr(path, '/');
    return strrchr(base ? base + 1 : path, '.');
}

static bool extension_equals(const char *ext, const char *wanted)
{
    while(*ext && *wanted) {
        if(tolower((unsigned char)*ext) != (unsigned char)*wanted) return false;
        ext++;
        wanted++;
    }
    return *ext == '\0' && *wanted == '\0';
}

bool iv_gallery_is_image(const char *path)
{
    const char *ext = path_extension(path);
    if(!ext) return false;
    for(size_t i = 0; i < EXTENSION_COUNT; i++)
        if(extension_equals(ext, extensions[i])) return true;
    return false;
}

bool iv_gallery_is_gif(const char *path)
{
    const char *ext = path_extension(path);
    return ext && extension_equals(ext, ".gif");
}

typedef struct {
    char *path;
    bool is_dir;
} iv_entry_t;

static int compare_entries(const void *a, const void *b)
{
    const iv_entry_t *ea = (const iv_entry_t *)a;
    const iv_entry_t *eb = (const iv_entry_t *)b;
    if(ea->is_dir != eb->is_dir)
        return ea->is_dir ? -1 : 1;
    return strcmp(ea->path, eb->path);
}

static bool push_entry(iv_entry_t **items, size_t *count, size_t *cap,
                       const char *path, bool is_dir)
{
    if(*count == *cap) {
        size_t next = *cap ? *cap * 2 : 32;
        iv_entry_t *grown = realloc(*items, next * sizeof(*grown));
        if(!grown) return false;
        *items = grown;
        *cap = next;
    }
    (*items)[*count].path = strdup(path);
    if(!(*items)[*count].path) return false;
    (*items)[*count].is_dir = is_dir;
    (*count)++;
    return true;
}

static bool commit_entries(iv_gallery_t *gallery, const char *dir,
                           iv_entry_t *items, size_t count)
{
    iv_gallery_free(gallery);
    snprintf(gallery->dir, sizeof(gallery->dir), "%s", dir);
    if(!count) {
        free(items);
        return true;
    }
    qsort(items, count, sizeof(*items), compare_entries);
    gallery->paths = calloc(count, sizeof(char *));
    gallery->is_dir = calloc(count, sizeof(bool));
    if(!gallery->paths || !gallery->is_dir) {
        for(size_t i = 0; i < count; i++) free(items[i].path);
        free(items);
        iv_gallery_free(gallery);
        return false;
    }
    for(size_t i = 0; i < count; i++) {
        gallery->paths[i] = items[i].path;
        gallery->is_dir[i] = items[i].is_dir;
    }
    gallery->count = count;
    free(items);
    return true;
}

bool iv_gallery_open_dir(iv_gallery_t *gallery, const char *dir_path)
{
    char resolved[PATH_MAX];
    if(!gallery || !dir_path || !realpath(dir_path, resolved))
        return false;
    DIR *handle = opendir(resolved);
    if(!handle)
        return false;
    iv_entry_t *items = NULL;
    size_t count = 0, cap = 0;
    struct dirent *entry;
    while((entry = readdir(handle)) != NULL) {
        if(entry->d_name[0] == '.') continue;
        char full[PATH_MAX];
        int n = snprintf(full, sizeof(full), "%s/%s",
                         strcmp(resolved, "/") == 0 ? "" : resolved,
                         entry->d_name);
        if(n <= 0 || (size_t)n >= sizeof(full)) continue;
        struct stat st;
        if(stat(full, &st) != 0) continue;
        if(S_ISDIR(st.st_mode)) {
            if(!push_entry(&items, &count, &cap, full, true)) goto fail;
        } else if(S_ISREG(st.st_mode) && iv_gallery_is_image(entry->d_name)) {
            if(!push_entry(&items, &count, &cap, full, false)) goto fail;
        }
    }
    closedir(handle);
    return commit_entries(gallery, resolved, items, count);
fail:
    closedir(handle);
    for(size_t i = 0; i < count; i++) free(items[i].path);
    free(items);
    return false;
}

bool iv_gallery_load(iv_gallery_t *gallery, const char *start_path)
{
    char resolved[PATH_MAX];
    char dir[PATH_MAX];
    if(!gallery || !start_path || !realpath(start_path, resolved))
        return false;
    strcpy(dir, resolved);
    char *slash = strrchr(dir, '/');
    if(!slash) return false;
    if(slash == dir) slash[1] = '\0';
    else *slash = '\0';

    DIR *handle = opendir(dir);
    if(!handle) return false;
    iv_entry_t *items = NULL;
    size_t count = 0, cap = 0;
    struct dirent *entry;
    bool found = false;
    while((entry = readdir(handle)) != NULL) {
        if(entry->d_name[0] == '.') continue;
        if(!iv_gallery_is_image(entry->d_name)) continue;
        char full[PATH_MAX];
        int n = snprintf(full, sizeof(full), "%s/%s",
                         strcmp(dir, "/") == 0 ? "" : dir, entry->d_name);
        if(n <= 0 || (size_t)n >= sizeof(full)) continue;
        if(!push_entry(&items, &count, &cap, full, false)) {
            closedir(handle);
            goto fail;
        }
        if(strcmp(full, resolved) == 0) found = true;
    }
    closedir(handle);
    if(!found && !push_entry(&items, &count, &cap, resolved, false))
        goto fail;
    if(!commit_entries(gallery, dir, items, count))
        return false;
    for(size_t i = 0; i < gallery->count; i++) {
        if(strcmp(gallery->paths[i], resolved) == 0) {
            gallery->current = i;
            break;
        }
    }
    return gallery->count > 0;
fail:
    for(size_t i = 0; i < count; i++) free(items[i].path);
    free(items);
    return false;
}

void iv_gallery_free(iv_gallery_t *gallery)
{
    if(!gallery) return;
    for(size_t i = 0; i < gallery->count; i++) free(gallery->paths[i]);
    free(gallery->paths);
    free(gallery->is_dir);
    memset(gallery, 0, sizeof(*gallery));
}

const char *iv_gallery_current(const iv_gallery_t *gallery)
{
    if(!gallery || gallery->current >= gallery->count) return "";
    return gallery->paths[gallery->current];
}

static bool move_image(iv_gallery_t *gallery, int dir)
{
    if(!gallery || !gallery->count) return false;
    size_t i = gallery->current;
    while(true) {
        if(dir < 0) {
            if(i == 0) return false;
            i--;
        } else {
            if(i + 1 >= gallery->count) return false;
            i++;
        }
        if(!gallery->is_dir || !gallery->is_dir[i]) {
            gallery->current = i;
            return true;
        }
    }
}

bool iv_gallery_prev(iv_gallery_t *gallery) { return move_image(gallery, -1); }
bool iv_gallery_next(iv_gallery_t *gallery) { return move_image(gallery, 1); }
