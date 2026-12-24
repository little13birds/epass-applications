#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <limits.h>

typedef struct {
    char **paths;
    bool *is_dir;
    size_t count;
    size_t current;
    char dir[PATH_MAX];
} iv_gallery_t;

bool iv_gallery_is_image(const char *path);
bool iv_gallery_is_gif(const char *path);
bool iv_gallery_load(iv_gallery_t *gallery, const char *start_path);
/* Scan a single directory (directories first, then images) without any index. */
bool iv_gallery_open_dir(iv_gallery_t *gallery, const char *dir_path);
void iv_gallery_free(iv_gallery_t *gallery);
const char *iv_gallery_current(const iv_gallery_t *gallery);
bool iv_gallery_prev(iv_gallery_t *gallery);
bool iv_gallery_next(iv_gallery_t *gallery);
