#include "guide_catalog.h"
#include "topics/topic_defs.h"

#include <stdio.h>
#include <string.h>

static const guide_entry_t *kAppRefs[] = {
    &g_entry_sonix,
    &g_entry_video,
    &g_entry_recorder,
    &g_entry_ebook,
    &g_entry_image,
    &g_entry_emulator,
    &g_entry_imu_cube,
    &g_entry_wallpaper,
};

/* Flatten referenced topic entries cleanly once at static lookup. */
static guide_entry_t g_apps_storage[8];
static guide_entry_t g_root_storage[4];
static bool g_inited = false;

static const guide_dir_t kAppsDir = {
    "apps", "内置应用指南", "8 个核心应用 · 入门 + 进阶拓扑",
    g_apps_storage, sizeof(g_apps_storage) / sizeof(g_apps_storage[0])
};

static const guide_dir_t kRootDir = {
    "root", "快速上手", "ArkEPass-Rev v0.6 · 使用手册",
    g_root_storage, sizeof(g_root_storage) / sizeof(g_root_storage[0])
};

static void ensure_init(void)
{
    if (g_inited)
        return;
    for (size_t i = 0; i < sizeof(kAppRefs) / sizeof(kAppRefs[0]); ++i)
        g_apps_storage[i] = *kAppRefs[i];

    g_root_storage[0] = g_entry_basics;
    g_root_storage[1] = g_entry_system;
    g_root_storage[2] = (guide_entry_t){
        "apps", "3. 内置应用指南", "8 个核心应用（入门 / 进阶目录）",
        GUIDE_ENTRY_DIR, &kAppsDir, NULL, 0
    };
    g_root_storage[3] = g_entry_maintenance;
    g_inited = true;
}

const guide_dir_t *guide_root_dir(void)
{
    ensure_init();
    return &kRootDir;
}

const guide_dir_t *guide_apps_dir(void)
{
    ensure_init();
    return &kAppsDir;
}

static bool match_entry(const guide_entry_t *e, const char *slug,
                        const guide_dir_t **out_dir,
                        const guide_entry_t **out_deck,
                        int *out_page)
{
    if (!e || !e->slug)
        return false;
    if (strcmp(e->slug, slug) == 0) {
        if (e->kind == GUIDE_ENTRY_DIR) {
            if (out_dir) *out_dir = e->dir;
            if (out_deck) *out_deck = NULL;
        } else {
            if (out_dir) *out_dir = NULL;
            if (out_deck) *out_deck = e;
        }
        if (out_page) *out_page = 0;
        return true;
    }
    return false;
}

static bool find_in_dir(const guide_dir_t *dir, const char *slug,
                        const guide_dir_t **out_dir,
                        const guide_entry_t **out_deck,
                        int *out_page)
{
    if (!dir)
        return false;
    for (size_t i = 0; i < dir->entry_count; ++i) {
        const guide_entry_t *e = &dir->entries[i];
        if (match_entry(e, slug, out_dir, out_deck, out_page))
            return true;
        if (e->kind == GUIDE_ENTRY_DIR && e->dir) {
            if (find_in_dir(e->dir, slug, out_dir, out_deck, out_page))
                return true;
        }
    }
    return false;
}

bool guide_resolve_slug(const char *slug,
                        const guide_dir_t **out_dir,
                        const guide_entry_t **out_deck,
                        int *out_page)
{
    ensure_init();
    if (!slug || !slug[0])
        return false;

    if (strcmp(slug, "root") == 0 || strcmp(slug, "home") == 0) {
        if (out_dir) *out_dir = &kRootDir;
        if (out_deck) *out_deck = NULL;
        if (out_page) *out_page = 0;
        return true;
    }
    if (strcmp(slug, "apps") == 0) {
        if (out_dir) *out_dir = &kAppsDir;
        if (out_deck) *out_deck = NULL;
        if (out_page) *out_page = 0;
        return true;
    }
    if (strcmp(slug, "cursor") == 0) {
        if (find_in_dir(&kRootDir, "system:adv", out_dir, out_deck, out_page)) {
            if (out_page) *out_page = 2;
            return true;
        }
        return false;
    }

    if (find_in_dir(&kRootDir, slug, out_dir, out_deck, out_page))
        return true;

    /* Allow legacy alias "sonix" -> "sonix_music" if ever passed. */
    if (strcmp(slug, "sonix") == 0)
        return find_in_dir(&kRootDir, "sonix_music", out_dir, out_deck, out_page);
    return false;
}

static bool build_path_to_dir(const guide_dir_t *cur, const guide_dir_t *target,
                              const guide_dir_t **stack, int *sel_stack, int depth)
{
    if (!cur || depth >= GUIDE_NAV_MAX_DEPTH)
        return false;
    stack[depth] = cur;
    sel_stack[depth] = 0;
    if (cur == target)
        return true;
    for (size_t i = 0; i < cur->entry_count; ++i) {
        const guide_entry_t *e = &cur->entries[i];
        if (e->kind == GUIDE_ENTRY_DIR && e->dir) {
            sel_stack[depth] = (int)i;
            if (build_path_to_dir(e->dir, target, stack, sel_stack, depth + 1))
                return true;
        }
    }
    return false;
}

static bool build_path_to_deck(const guide_dir_t *cur, const guide_entry_t *target,
                               const guide_dir_t **stack, int *sel_stack,
                               int depth, int *out_depth)
{
    if (!cur || depth >= GUIDE_NAV_MAX_DEPTH)
        return false;
    stack[depth] = cur;
    for (size_t i = 0; i < cur->entry_count; ++i) {
        const guide_entry_t *e = &cur->entries[i];
        sel_stack[depth] = (int)i;
        if (e == target) {
            *out_depth = depth;
            return true;
        }
        if (e->kind == GUIDE_ENTRY_DIR && e->dir) {
            if (build_path_to_deck(e->dir, target, stack, sel_stack, depth + 1, out_depth))
                return true;
        }
    }
    return false;
}

void guide_nav_init(guide_nav_t *nav, bool first_boot, const char *topic_slug,
                    bool return_mode)
{
    ensure_init();
    if (!nav)
        return;
    memset(nav, 0, sizeof(*nav));
    nav->first_boot = first_boot;
    nav->return_mode = return_mode;
    nav->stack[0] = &kRootDir;
    nav->depth = 0;
    nav->entry_depth = 0;

    if (topic_slug && topic_slug[0]) {
        const guide_dir_t *tdir = NULL;
        const guide_entry_t *tdeck = NULL;
        int tpage = 0;
        if (guide_resolve_slug(topic_slug, &tdir, &tdeck, &tpage)) {
            nav->first_boot = false;
            if (tdir) {
                (void)build_path_to_dir(&kRootDir, tdir, nav->stack, nav->sel_stack, 0);
                int d = 0;
                while (d + 1 < GUIDE_NAV_MAX_DEPTH && nav->stack[d] != tdir)
                    d++;
                nav->depth = d;
                nav->entry_depth = return_mode ? d : 0;
                nav->entered_in_deck = false;
                nav->in_deck = false;
                return;
            }
            if (tdeck) {
                int d = 0;
                (void)build_path_to_deck(&kRootDir, tdeck, nav->stack, nav->sel_stack, 0, &d);
                nav->depth = d;
                nav->entry_depth = return_mode ? d : 0;
                nav->entered_in_deck = true;
                nav->in_deck = true;
                nav->active_deck = tdeck;
                nav->page_index = tpage;
                return;
            }
        }
    }

    if (first_boot) {
        nav->depth = 0;
        nav->sel_stack[0] = 0;
        nav->in_deck = true;
        nav->active_deck = &g_root_storage[0];
        nav->page_index = 0;
    }
}

const guide_dir_t *guide_nav_current_dir(const guide_nav_t *nav)
{
    if (!nav || nav->depth < 0 || nav->depth >= GUIDE_NAV_MAX_DEPTH)
        return NULL;
    return nav->stack[nav->depth];
}

int guide_nav_current_sel(const guide_nav_t *nav)
{
    if (!nav || nav->depth < 0 || nav->depth >= GUIDE_NAV_MAX_DEPTH)
        return 0;
    return nav->sel_stack[nav->depth];
}

static void leave_deck(guide_nav_t *nav)
{
    if (nav->first_boot) {
        nav->mark_done = true;
        nav->should_exit = true;
        return;
    }
    if (nav->return_mode && nav->entered_in_deck && nav->depth == nav->entry_depth) {
        nav->should_exit = true;
        return;
    }
    nav->in_deck = false;
    nav->active_deck = NULL;
    nav->page_index = 0;
}

bool guide_nav_apply(guide_nav_t *nav, guide_input_t input)
{
    if (!nav || nav->should_exit)
        return false;

    if (!nav->in_deck) {
        const guide_dir_t *dir = guide_nav_current_dir(nav);
        if (!dir || dir->entry_count == 0)
            return false;
        int n = (int)dir->entry_count;
        int sel = nav->sel_stack[nav->depth];
        switch (input) {
        case GUIDE_INPUT_PREV:
            nav->sel_stack[nav->depth] = (sel + n - 1) % n;
            return true;
        case GUIDE_INPUT_NEXT:
            nav->sel_stack[nav->depth] = (sel + 1) % n;
            return true;
        case GUIDE_INPUT_ENTER: {
            const guide_entry_t *e = &dir->entries[sel];
            if (e->kind == GUIDE_ENTRY_DIR && e->dir && nav->depth + 1 < GUIDE_NAV_MAX_DEPTH) {
                nav->depth++;
                nav->stack[nav->depth] = e->dir;
                nav->sel_stack[nav->depth] = 0;
                return true;
            }
            if (e->kind == GUIDE_ENTRY_DECK && e->pages && e->page_count > 0) {
                nav->in_deck = true;
                nav->active_deck = e;
                nav->page_index = 0;
                return true;
            }
            return false;
        }
        case GUIDE_INPUT_BACK:
            if (nav->return_mode && nav->depth <= nav->entry_depth) {
                nav->should_exit = true;
                return true;
            }
            if (nav->depth > 0) {
                nav->depth--;
                return true;
            }
            nav->should_exit = true;
            return true;
        default:
            return false;
        }
    }

    const guide_entry_t *deck = nav->active_deck;
    int total = (deck && deck->page_count > 0) ? (int)deck->page_count : 1;
    switch (input) {
    case GUIDE_INPUT_PREV:
        if (nav->page_index > 0) {
            nav->page_index--;
            return true;
        }
        return false;
    case GUIDE_INPUT_NEXT:
        if (nav->page_index < total - 1) {
            nav->page_index++;
            return true;
        }
        return false;
    case GUIDE_INPUT_ENTER:
        if (nav->page_index < total - 1) {
            nav->page_index++;
            return true;
        }
        leave_deck(nav);
        return true;
    case GUIDE_INPUT_BACK:
        leave_deck(nav);
        return true;
    default:
        return false;
    }
}

void guide_nav_breadcrumb(const guide_nav_t *nav, char *out, size_t cap,
                          bool include_leaf)
{
    if (!nav || !out || cap == 0)
        return;
    out[0] = '\0';
    size_t pos = 0;
    for (int i = 0; i <= nav->depth; ++i) {
        const guide_dir_t *d = nav->stack[i];
        if (!d || !d->title)
            continue;
        if (pos > 0 && pos + 3 < cap) {
            pos += (size_t)snprintf(out + pos, cap - pos, " / ");
        }
        pos += (size_t)snprintf(out + pos, cap - pos, "%s", d->title);
    }
    if (include_leaf && nav->in_deck && nav->active_deck && nav->active_deck->title) {
        if (pos > 0 && pos + 3 < cap)
            pos += (size_t)snprintf(out + pos, cap - pos, " / ");
        (void)snprintf(out + pos, cap - pos, "%s", nav->active_deck->title);
    }
}
