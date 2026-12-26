#pragma once
#include "epass_paths.h"
#include "resume.h"
static inline bool vp_recent_file(char *out, size_t cap, bool create_parent)
{
    return epass_config_path("video_player", "recent", out, cap, create_parent);
}
enum { HISTORY_LIMIT = 16 };
typedef struct {
    vp_bookmark_t id;
    unsigned duration, width, height, frame_us;
} vp_seen_t;

typedef struct {
    vp_seen_t rec[HISTORY_LIMIT];
    unsigned count;
    bool dirty;
} vp_history_t;

static int find_seen(const vp_history_t *h, const char *name)
{
    for (unsigned i = 0; i < h->count; i++)
        if (!strcmp(name, h->rec[i].id.name))
            return (int)i;
    return -1;
}

static void history_add(vp_history_t *h, vp_seen_t entry)
{
    int i = find_seen(h, entry.id.name);
    if (i < 0)
        i = h->count < HISTORY_LIMIT ? (int)h->count++ : HISTORY_LIMIT - 1;
    memmove(h->rec + 1, h->rec, (size_t)i * sizeof entry);
    h->rec[0] = entry;
    h->dirty = true;
}

static bool history_remove_at(vp_history_t *h, unsigned idx)
{
    if (!h || idx >= h->count)
        return false;
    memmove(h->rec + idx, h->rec + idx + 1, (size_t)(h->count - idx - 1u) * sizeof(h->rec[0]));
    h->count--;
    h->dirty = true;
    return true;
}

static void history_clear(vp_history_t *h)
{
    if (!h)
        return;
    h->count = 0;
    h->dirty = true;
}

static bool history_save(vp_history_t *h)
{
    if (!h->dirty)
        return true;
    char text[384 * HISTORY_LIMIT];
    size_t used = 0;
    for (unsigned i = 0; i < h->count; i++) {
        const vp_seen_t *r = &h->rec[i];
        int n =
            snprintf(text + used, sizeof text - used, "V1 %lld %lld %u %u %u %u\t%s\n", r->id.bytes,
                     r->id.modified, r->duration, r->width, r->height, r->frame_us, r->id.name);
        if (n < 0 || (size_t)n >= sizeof text - used)
            return false;
        used += n;
    }
    char recent_file[512];
    if (!vp_recent_file(recent_file, sizeof(recent_file), true) ||
        !epass_replace_file(recent_file, text, used))
        return false;
    h->dirty = false;
    return true;
}

static void history_load(vp_history_t *h)
{
    char recent_file[512];
    FILE *f = vp_recent_file(recent_file, sizeof(recent_file), false)
                  ? fopen(recent_file, "rb") : NULL;
    if (!f)
        return;
    char line[384];
    for (int i = 0; i < HISTORY_LIMIT && fgets(line, sizeof line, f); i++) {
        char *end = strchr(line, '\n'), *tab = strchr(line, '\t');
        if (!end || !tab || tab >= end)
            break;
        *end = *tab = 0;
        char *name = tab + 1, extra;
        vp_seen_t r = {0};
        if (sscanf(line, "V1 %18lld %18lld %9u %6u %6u %9u%c", &r.id.bytes, &r.id.modified,
                   &r.duration, &r.width, &r.height, &r.frame_us, &extra) != 6 ||
            !*name || strlen(name) >= sizeof r.id.name || find_seen(h, name) >= 0)
            continue;
        char path[sizeof(VIDEO_DIR) + 258];
        snprintf(path, sizeof path, VIDEO_DIR "/%s", name);
        vp_bookmark_t actual;
        strcpy(r.id.name, name);
        if (vp_identify(&actual, path) && vp_same_file(&actual, &r.id))
            h->rec[h->count++] = r;
    }
    fclose(f);
}
