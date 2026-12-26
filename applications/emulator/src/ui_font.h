#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "epass_game.h"

/* Optional UTF-8 renderer backed by the system shared FreeType font
 * Uses the shared dual-path resolver (epass_font.h):
 *   /sd/resources/fonts/ -> /usr/share/fonts/epass/SourceHanSansSC-Regular.otf.
 * When FreeType or the
 * font file is unavailable (e.g. host unit tests), falls back cleanly to the
 * built-in 5x7 ASCII font so callers stay identical. */
void ui_font_init(void);
void ui_font_deinit(void);
bool ui_font_has_utf8(void);

/* Draws one single-line UTF-8 string clipped/ellipsized to max_width px. */
void ui_font_draw_fit(game_framebuffer_t *fb, int x, int y, const char *utf8,
                      int max_width, int px_size, uint32_t argb);
