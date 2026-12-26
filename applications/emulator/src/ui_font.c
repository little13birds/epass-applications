#include "ui_font.h"

#include <stdlib.h>
#include <string.h>

#include "ui_gfx.h"

#ifndef EMU_HAVE_FREETYPE

void ui_font_init(void) {}
void ui_font_deinit(void) {}
bool ui_font_has_utf8(void) { return false; }

void ui_font_draw_fit(game_framebuffer_t *fb, int x, int y, const char *utf8,
                      int max_width, int px_size, uint32_t argb)
{
    (void)px_size;
    if (!fb || !utf8)
        return;
    size_t max_chars = max_width > 0 ? (size_t)(max_width / 12) : 0;
    char fit[64];
    ui_text_fit(fit, sizeof(fit), utf8,
                max_chars < sizeof(fit) - 1 ? max_chars : sizeof(fit) - 1);
    game_draw_text(fb, x, y + 3, fit, 2, argb);
}

#else

#include <ft2build.h>
#include FT_FREETYPE_H

#ifndef EMU_UTF8_FONT_PATH
#ifdef FONT_REGISTRY_DIR
#define EMU_UTF8_FONT_PATH FONT_REGISTRY_DIR "/SourceHanSansSC-Regular.otf"
#else
#define EMU_UTF8_FONT_PATH "/usr/share/fonts/epass/SourceHanSansSC-Regular.otf"
#endif
#endif

#define GLYPH_CACHE_SIZE 256u

typedef struct {
    bool valid;
    uint32_t cp;
    int px_size;
    int advance;
    int left;
    int top;
    int width;
    int height;
    uint8_t *alpha;
} glyph_entry_t;

static FT_Library g_ft;
static FT_Face g_face;
static int g_cur_px;
static bool g_ready;
static glyph_entry_t g_cache[GLYPH_CACHE_SIZE];

static void cache_clear(void)
{
    for (unsigned i = 0; i < GLYPH_CACHE_SIZE; ++i) {
        free(g_cache[i].alpha);
        g_cache[i] = (glyph_entry_t){0};
    }
}

void ui_font_init(void)
{
    if (g_ready)
        return;
    if (FT_Init_FreeType(&g_ft) != 0)
        return;
    const char *candidates[] = {
        EMU_UTF8_FONT_PATH,
        "/usr/share/fonts/epass/SourceHanSansSC-Regular.otf",
        NULL
    };
    for (int i = 0; candidates[i]; ++i) {
        if (FT_New_Face(g_ft, candidates[i], 0, &g_face) == 0) {
            g_cur_px = 0;
            g_ready = true;
            return;
        }
    }
    FT_Done_FreeType(g_ft);
    g_ft = NULL;
}

void ui_font_deinit(void)
{
    cache_clear();
    if (g_face) {
        FT_Done_Face(g_face);
        g_face = NULL;
    }
    if (g_ft) {
        FT_Done_FreeType(g_ft);
        g_ft = NULL;
    }
    g_cur_px = 0;
    g_ready = false;
}

bool ui_font_has_utf8(void)
{
    return g_ready;
}

static uint32_t utf8_next(const char **p)
{
    const unsigned char *s = (const unsigned char *)*p;
    if (!s || !*s)
        return 0;
    if (s[0] < 0x80u) {
        *p += 1;
        return s[0];
    }
    if ((s[0] & 0xe0u) == 0xc0u && (s[1] & 0xc0u) == 0x80u) {
        uint32_t cp = ((uint32_t)(s[0] & 0x1fu) << 6) | (uint32_t)(s[1] & 0x3fu);
        *p += 2;
        return cp;
    }
    if ((s[0] & 0xf0u) == 0xe0u && (s[1] & 0xc0u) == 0x80u &&
        (s[2] & 0xc0u) == 0x80u) {
        uint32_t cp = ((uint32_t)(s[0] & 0x0fu) << 12) |
                      ((uint32_t)(s[1] & 0x3fu) << 6) |
                      (uint32_t)(s[2] & 0x3fu);
        *p += 3;
        return cp;
    }
    if ((s[0] & 0xf8u) == 0xf0u && (s[1] & 0xc0u) == 0x80u &&
        (s[2] & 0xc0u) == 0x80u && (s[3] & 0xc0u) == 0x80u) {
        uint32_t cp = ((uint32_t)(s[0] & 0x07u) << 18) |
                      ((uint32_t)(s[1] & 0x3fu) << 12) |
                      ((uint32_t)(s[2] & 0x3fu) << 6) |
                      (uint32_t)(s[3] & 0x3fu);
        *p += 4;
        return cp;
    }
    *p += 1;
    return '?';
}

static const glyph_entry_t *get_glyph(uint32_t cp, int px_size)
{
    if (!g_ready || px_size <= 0)
        return NULL;
    unsigned idx = ((cp * 2654435761u) ^ (unsigned)px_size) & (GLYPH_CACHE_SIZE - 1u);
    glyph_entry_t *slot = &g_cache[idx];
    if (slot->valid && slot->cp == cp && slot->px_size == px_size)
        return slot;
    if (g_cur_px != px_size) {
        if (FT_Set_Pixel_Sizes(g_face, 0, (FT_UInt)px_size) != 0)
            return NULL;
        g_cur_px = px_size;
    }
    if (FT_Load_Char(g_face, (FT_ULong)cp, FT_LOAD_RENDER) != 0)
        return NULL;
    FT_GlyphSlot g = g_face->glyph;
    free(slot->alpha);
    slot->alpha = NULL;
    slot->valid = true;
    slot->cp = cp;
    slot->px_size = px_size;
    slot->advance = (int)((g->advance.x + 32) >> 6);
    slot->left = g->bitmap_left;
    slot->top = g->bitmap_top;
    slot->width = (int)g->bitmap.width;
    slot->height = (int)g->bitmap.rows;
    if (slot->width > 0 && slot->height > 0 && g->bitmap.buffer) {
        size_t sz = (size_t)slot->width * (size_t)slot->height;
        slot->alpha = malloc(sz);
        if (slot->alpha) {
            for (int r = 0; r < slot->height; ++r) {
                memcpy(slot->alpha + (size_t)r * (size_t)slot->width,
                       g->bitmap.buffer + r * g->bitmap.pitch,
                       (size_t)slot->width);
            }
        } else {
            slot->width = slot->height = 0;
        }
    }
    return slot;
}

static void blend_pixel(game_framebuffer_t *fb, int x, int y,
                        uint32_t argb, uint8_t alpha)
{
    if (!alpha || x < 0 || y < 0 || x >= fb->width || y >= fb->height)
        return;
    uint8_t *row = (uint8_t *)fb->pixels + (size_t)y * fb->pitch;
    unsigned sr = (argb >> 16) & 0xffu;
    unsigned sg = (argb >> 8) & 0xffu;
    unsigned sb = argb & 0xffu;
    if (fb->format == GAME_PIXEL_FORMAT_RGB565) {
        uint16_t dst = ((uint16_t *)row)[x];
        unsigned dr = ((dst >> 11) & 0x1fu) * 255u / 31u;
        unsigned dg = ((dst >> 5) & 0x3fu) * 255u / 63u;
        unsigned db = (dst & 0x1fu) * 255u / 31u;
        unsigned r = (sr * alpha + dr * (255u - alpha)) / 255u;
        unsigned g = (sg * alpha + dg * (255u - alpha)) / 255u;
        unsigned b = (sb * alpha + db * (255u - alpha)) / 255u;
        ((uint16_t *)row)[x] = (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
    } else {
        uint32_t dst = ((uint32_t *)row)[x];
        unsigned dr = (dst >> 16) & 0xffu;
        unsigned dg = (dst >> 8) & 0xffu;
        unsigned db = dst & 0xffu;
        unsigned r = (sr * alpha + dr * (255u - alpha)) / 255u;
        unsigned g = (sg * alpha + dg * (255u - alpha)) / 255u;
        unsigned b = (sb * alpha + db * (255u - alpha)) / 255u;
        ((uint32_t *)row)[x] = 0xff000000u | (r << 16) | (g << 8) | b;
    }
}

void ui_font_draw_fit(game_framebuffer_t *fb, int x, int y, const char *utf8,
                      int max_width, int px_size, uint32_t argb)
{
    if (!fb || !utf8 || !*utf8 || max_width <= 0)
        return;
    if (!g_ready) {
        size_t max_chars = (size_t)(max_width / 12);
        char fit[64];
        ui_text_fit(fit, sizeof(fit), utf8,
                    max_chars < sizeof(fit) - 1 ? max_chars : sizeof(fit) - 1);
        game_draw_text(fb, x, y + 3, fit, 2, argb);
        return;
    }
    const glyph_entry_t *dot = get_glyph('.', px_size);
    int dots_w = dot ? dot->advance * 3 : px_size;

    uint32_t cps[96];
    int n = 0;
    int total_w = 0;
    bool overflow = false;
    const char *p = utf8;
    while (*p && n < 96) {
        uint32_t cp = utf8_next(&p);
        const glyph_entry_t *g = get_glyph(cp, px_size);
        int adv = g ? g->advance : px_size / 2;
        if (total_w + adv > max_width) {
            overflow = true;
            break;
        }
        cps[n++] = cp;
        total_w += adv;
    }
    if (!overflow && *p)
        overflow = true;
    if (overflow) {
        while (n > 0) {
            const glyph_entry_t *g = get_glyph(cps[n - 1], px_size);
            int adv = g ? g->advance : px_size / 2;
            if (total_w + dots_w <= max_width)
                break;
            total_w -= adv;
            --n;
        }
        for (int i = 0; i < 3 && n < 96; ++i)
            cps[n++] = '.';
    }

    int pen_x = x;
    int baseline = y + px_size - 2;
    for (int i = 0; i < n; ++i) {
        const glyph_entry_t *g = get_glyph(cps[i], px_size);
        if (!g)
            continue;
        if (g->alpha) {
            int gx = pen_x + g->left;
            int gy = baseline - g->top;
            for (int r = 0; r < g->height; ++r) {
                for (int c = 0; c < g->width; ++c) {
                    uint8_t a = g->alpha[(size_t)r * (size_t)g->width + (size_t)c];
                    if (a)
                        blend_pixel(fb, gx + c, gy + r, argb, a);
                }
            }
        }
        pen_x += g->advance;
    }
}

#endif
