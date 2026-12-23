#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <strings.h>

/* Shared type markers for directory/browse rows.
 * File rows intentionally have no tag. Colours mirror the EPASS theme
 * accents (text stays EPASS_COL_TEXT) so music and the picker views agree. */
typedef enum {
    EPASS_BROWSE_TAG_NONE = 0,
    EPASS_BROWSE_TAG_DIRECTORY,
    EPASS_BROWSE_TAG_CUE_GROUP,
} epass_browse_tag_t;

typedef struct {
    const char *text;
    uint32_t color;
} epass_browse_tag_style_t;

static inline epass_browse_tag_style_t epass_browse_tag_style(epass_browse_tag_t tag)
{
    switch (tag) {
    case EPASS_BROWSE_TAG_DIRECTORY:
        return (epass_browse_tag_style_t){"[目录]", 0x9bc8ff};
    case EPASS_BROWSE_TAG_CUE_GROUP:
        return (epass_browse_tag_style_t){"[分轨]", 0xf4b942};
    default:
        return (epass_browse_tag_style_t){"", 0xffffff};
    }
}

/* A CUE container borrows the folder-like virtual path "<name>.cue/NN" in
 * the music library. Its visible marker must be 分轨, never 目录. */
static inline bool epass_browse_is_cue_name(const char *name)
{
    if (!name)
        return false;
    const char *dot = strrchr(name, '.');
    return dot && dot[1] && !strcasecmp(dot, ".cue");
}
