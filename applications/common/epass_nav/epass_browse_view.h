#pragma once

#include "epass_marquee.h"
#include "epass_picker.h"

/* The repeated 1/2 event moves this many rows while browsing. */
#define EPASS_BROWSE_REPEAT_STEP 3

/*
 * Directory-specific view layer. It owns the row presentation contract
 * (name + tag) and focus marquee; apps only supply adapters and navigation.
 * The generic picker is used as the drawing primitive, while all directory
 * behaviour lives here instead of in each application.
 */
typedef struct {
    epass_picker_t *picker;
    epass_picker_name_t name;
    epass_picker_tag_t tag;
    void *context;
    size_t selected;
} epass_browse_view_t;

static inline void epass_browse_view_attach(epass_browse_view_t *view, epass_picker_t *picker)
{
    if (!view)
        return;
    memset(view, 0, sizeof(*view));
    view->picker = picker;
}

static inline void epass_browse_view_refresh(epass_browse_view_t *view, size_t count,
                                             size_t selected, epass_picker_name_t name,
                                             epass_picker_tag_t tag, void *context)
{
    if (!view || !view->picker)
        return;
    view->name = name;
    view->tag = tag;
    view->context = context;
    view->selected = selected;
    epass_picker_refresh_tagged(view->picker, count, selected, name, tag, context);
}
