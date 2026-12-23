#include "gallery.h"

#include <ctype.h>
#include <string.h>

static const char *extensions[] = {".jpg", ".jpeg", ".png", ".bmp", ".gif"};
#define EXTENSION_COUNT (sizeof(extensions) / sizeof(extensions[0]))

static const char *path_extension(const char *path)
{
    const char *base = strrchr(path, '/');
    const char *dot = strrchr(base ? base + 1 : path, '.');
    return dot;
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

static void update_path(iv_gallery_t *gallery)
{
    size_t prefix = strlen(gallery->directory);
    memcpy(gallery->path, gallery->directory, prefix);
    /* media_files_load_names checks prefix + name against PATH_MAX. */
    strcpy(gallery->path + prefix, gallery->files.paths[gallery->files.current]);
}

bool iv_gallery_load(iv_gallery_t *gallery, const char *start_path)
{
    if(!media_files_load_names(&gallery->files, gallery->directory, start_path, iv_gallery_is_image))
        return false;
    update_path(gallery);
    return true;
}

void iv_gallery_free(iv_gallery_t *gallery)
{
    media_files_free(&gallery->files);
}

const char *iv_gallery_current(const iv_gallery_t *gallery)
{
    return gallery->path;
}

bool iv_gallery_prev(iv_gallery_t *gallery)
{
    if(gallery->files.current == 0) return false;
    gallery->files.current--;
    update_path(gallery);
    return true;
}

bool iv_gallery_next(iv_gallery_t *gallery)
{
    if(gallery->files.current + 1 >= gallery->files.count) return false;
    gallery->files.current++;
    update_path(gallery);
    return true;
}
