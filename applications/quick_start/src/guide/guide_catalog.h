#pragma once

#include <stdbool.h>
#include <stddef.h>

#define GUIDE_NAV_MAX_DEPTH 6

typedef enum {
    GUIDE_KIND_KEYMAP = 0,
    GUIDE_KIND_SELFTEST,
    GUIDE_KIND_SHOT,
    GUIDE_KIND_CARD,
    GUIDE_KIND_COMMUNITY,
} guide_page_kind_t;

typedef struct {
    const char *title;
    guide_page_kind_t kind;
    const char *shot_name; /* optional basename under assets/shots/<w>/ */
    const char *summary;   /* one-line highlight banner on CARD pages */
    const char *body;      /* wrapped bullet body (supports #RRGGBB text#) */
    const char *keys_tip;  /* compact bottom keycap bar */
} guide_page_t;

typedef enum {
    GUIDE_ENTRY_DIR = 0,
    GUIDE_ENTRY_DECK,
} guide_entry_kind_t;

struct guide_dir;

typedef struct {
    const char *slug;
    const char *title;
    const char *subtitle;
    guide_entry_kind_t kind;
    const struct guide_dir *dir;   /* valid when kind == GUIDE_ENTRY_DIR */
    const guide_page_t *pages;     /* valid when kind == GUIDE_ENTRY_DECK */
    size_t page_count;
} guide_entry_t;

typedef struct guide_dir {
    const char *slug;
    const char *title;
    const char *subtitle;
    const guide_entry_t *entries;
    size_t entry_count;
} guide_dir_t;

typedef enum {
    GUIDE_INPUT_PREV = 1,
    GUIDE_INPUT_NEXT,
    GUIDE_INPUT_ENTER,
    GUIDE_INPUT_BACK,
} guide_input_t;

typedef struct {
    const guide_dir_t *stack[GUIDE_NAV_MAX_DEPTH];
    int sel_stack[GUIDE_NAV_MAX_DEPTH];
    int depth;                 /* 0 = root directory */
    int entry_depth;           /* return_mode exits when backing out of here */
    bool entered_in_deck;      /* true if --topic landed directly inside a deck */
    bool in_deck;
    const guide_entry_t *active_deck;
    int page_index;
    bool first_boot;
    bool return_mode;
    bool should_exit;
    bool mark_done;
} guide_nav_t;

const guide_dir_t *guide_root_dir(void);
const guide_dir_t *guide_apps_dir(void);

/* Resolves slugs such as "basics", "apps", "cursor", "sonix_music",
 * "sonix_music:intro", "sonix_music:adv". */
bool guide_resolve_slug(const char *slug,
                        const guide_dir_t **out_dir,
                        const guide_entry_t **out_deck,
                        int *out_page);

void guide_nav_init(guide_nav_t *nav, bool first_boot, const char *topic_slug,
                    bool return_mode);
/* Returns true if the visible directory/selection/page changed. */
bool guide_nav_apply(guide_nav_t *nav, guide_input_t input);

const guide_dir_t *guide_nav_current_dir(const guide_nav_t *nav);
int guide_nav_current_sel(const guide_nav_t *nav);
/* Writes breadcrumb trail like "快速上手 > 内置应用指南 > 音乐播放器". */
void guide_nav_breadcrumb(const guide_nav_t *nav, char *out, size_t cap,
                          bool include_leaf);
