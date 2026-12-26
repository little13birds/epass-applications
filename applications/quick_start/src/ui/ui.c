#define _POSIX_C_SOURCE 200809L

#include "ui.h"
#include "../guide/guide_catalog.h"
#include "../system/storage.h"
#include "../system/sysinfo.h"
#include "../system/ve_check.h"

#include <lvgl.h>
#include <src/misc/cache/instance/lv_image_cache.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "epass_font.h"

#ifndef FONT_REGISTRY_DIR
#define FONT_REGISTRY_DIR "/usr/share/fonts/epass" /* dev fallback */
#endif
#ifndef FONT_TITLE_PATH
#define FONT_TITLE_PATH NULL
#endif
#ifndef FONT_BODY_PATH
#define FONT_BODY_PATH NULL
#endif

#define COMMUNITY_URL "https://epm.iccmc.cc"

/* 稳定中性深色主题（全手册统一，仅 3 个克制语义高亮色） */
#define COL_BG      lv_color_hex(0x101317)
#define COL_CHROME  lv_color_hex(0x0b0e12)
#define COL_CARD    lv_color_hex(0x171c23)
#define COL_CARD_HI lv_color_hex(0x1e2835)
#define COL_RULE    lv_color_hex(0x2c333d)
#define COL_RULE_S  lv_color_hex(0x1e242c)
#define COL_BORDER  COL_RULE
#define COL_TEXT    lv_color_hex(0xeef2f6)
#define COL_MUTED   lv_color_hex(0x9aa5b4)
#define COL_DIM     lv_color_hex(0x66707e)
#define COL_ACCENT  lv_color_hex(0x6ab8f5) /* 章节 / 常规重点 / 选中 */
#define COL_LONG    lv_color_hex(0xe8a848) /* 长按 / 隐藏操作 */
#define COL_DANGER  lv_color_hex(0xe06666) /* 停止 / 删除 / 退出 */
#define COL_OK      lv_color_hex(0x62c96a)
#define COL_WARN    lv_color_hex(0xe8a848)

typedef enum { ARROW_LEFT, ARROW_RIGHT, ARROW_DOWN_LEFT, ARROW_UP_LEFT } arrow_dir_t;

#define MAX_ARROWS 8
#define FADE_MS 100

struct tutorial_ui {
    tutorial_platform_t *platform;
    lv_font_t *font_title, *font_body, *font_small, *font_micro;
    lv_obj_t *root;
    lv_obj_t *page;
    lv_obj_t *hint, *pageno;
    guide_nav_t nav;
    bool is_720;
    char base_dir[192];

    lv_point_precise_t arrow_pts[MAX_ARROWS][5];
    int arrow_count;

    /* 按需单张截图缓存（避免一次性常驻数十张解码位图） */
    lv_draw_buf_t *shot_buf;
    char shot_cached_name[48];

    /* 滚动长文本区（确认键 KEY_3 开关自动来回缓慢滚动） */
    lv_obj_t *body_scroll;
    bool auto_scroll;
    int scroll_dir;
    int scroll_max;
    float scroll_pos;
    uint32_t scroll_last_ms;
    uint32_t scroll_pause_until;

    /* 设备自检 (异步 VE 检测) */
    ve_check_result_t ve;
    bool ve_started, ve_shown;
    bool warn_static;
    lv_obj_t *ve_value, *ve_detail;
    lv_obj_t *summary;
};

static int scaled(const tutorial_ui_t *ui, int value)
{
    return value * ui->platform->width / 360;
}

static lv_font_t *load_font(epass_font_role_t role, int px)
{
    char path[512];
    if (!epass_font_resolve(role, NULL, path, sizeof(path)))
        return NULL;
    return lv_freetype_font_create(path, LV_FREETYPE_FONT_RENDER_MODE_BITMAP,
                                   (uint32_t)px, LV_FREETYPE_FONT_STYLE_NORMAL);
}

static lv_obj_t *make_label(lv_obj_t *parent, const char *text,
                            const lv_font_t *font, lv_color_t color)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, color, 0);
    return label;
}

static void drop_cached_shot(tutorial_ui_t *ui)
{
    if (!ui->shot_buf)
        return;
    lv_image_cache_drop(ui->shot_buf);
    lv_draw_buf_destroy(ui->shot_buf);
    ui->shot_buf = NULL;
    ui->shot_cached_name[0] = '\0';
}

static lv_draw_buf_t *load_shot_lazy(tutorial_ui_t *ui, const char *name)
{
    if (!name || !name[0])
        return NULL;
    if (ui->shot_buf && strcmp(ui->shot_cached_name, name) == 0)
        return ui->shot_buf;

    drop_cached_shot(ui);

    char fs_path[288];
    int sz_dir = scaled(ui, 180);
    snprintf(fs_path, sizeof(fs_path), "%s/assets/shots/%d/%s.jpg",
             ui->base_dir, sz_dir, name);
    if (access(fs_path, R_OK) != 0)
        return NULL;

    char src[296];
    snprintf(src, sizeof(src), "A:%s", fs_path);

    int w = sz_dir;
    int h = w * ui->platform->height / ui->platform->width;
    lv_draw_buf_t *buf = lv_draw_buf_create(w, h, LV_COLOR_FORMAT_RGB565, LV_STRIDE_AUTO);
    if (!buf)
        return NULL;

    lv_obj_t *canvas = lv_canvas_create(ui->root);
    lv_obj_add_flag(canvas, LV_OBJ_FLAG_HIDDEN);
    lv_canvas_set_draw_buf(canvas, buf);

    lv_layer_t layer;
    lv_canvas_init_layer(canvas, &layer);
    lv_draw_image_dsc_t dsc;
    lv_draw_image_dsc_init(&dsc);
    dsc.src = src;
    lv_area_t area = { 0, 0, w - 1, h - 1 };
    lv_draw_image(&layer, &dsc, &area);
    lv_canvas_finish_layer(canvas, &layer);
    lv_obj_delete(canvas);

    ui->shot_buf = buf;
    snprintf(ui->shot_cached_name, sizeof(ui->shot_cached_name), "%s", name);
    return buf;
}

static void make_arrow_color(tutorial_ui_t *ui, lv_obj_t *parent, arrow_dir_t dir,
                             int x, int y, int s, lv_color_t color)
{
    if (ui->arrow_count >= MAX_ARROWS) return;
    lv_point_precise_t *p = ui->arrow_pts[ui->arrow_count++];
    switch (dir) {
    case ARROW_LEFT:
        p[0] = (lv_point_precise_t){ s * 35 / 100, s * 10 / 100 };
        p[1] = (lv_point_precise_t){ 0, s / 2 };
        p[2] = (lv_point_precise_t){ s * 35 / 100, s * 90 / 100 };
        p[3] = (lv_point_precise_t){ 0, s / 2 };
        p[4] = (lv_point_precise_t){ s, s / 2 };
        break;
    case ARROW_RIGHT:
        p[0] = (lv_point_precise_t){ s * 65 / 100, s * 10 / 100 };
        p[1] = (lv_point_precise_t){ s, s / 2 };
        p[2] = (lv_point_precise_t){ s * 65 / 100, s * 90 / 100 };
        p[3] = (lv_point_precise_t){ s, s / 2 };
        p[4] = (lv_point_precise_t){ 0, s / 2 };
        break;
    case ARROW_DOWN_LEFT:
        p[0] = (lv_point_precise_t){ 0, s / 2 };
        p[1] = (lv_point_precise_t){ 0, s };
        p[2] = (lv_point_precise_t){ s / 2, s };
        p[3] = (lv_point_precise_t){ 0, s };
        p[4] = (lv_point_precise_t){ s, 0 };
        break;
    case ARROW_UP_LEFT:
        p[0] = (lv_point_precise_t){ 0, s / 2 };
        p[1] = (lv_point_precise_t){ 0, 0 };
        p[2] = (lv_point_precise_t){ s / 2, 0 };
        p[3] = (lv_point_precise_t){ 0, 0 };
        p[4] = (lv_point_precise_t){ s, s };
        break;
    }
    lv_obj_t *line = lv_line_create(parent);
    lv_line_set_points(line, p, 5);
    lv_obj_set_style_line_width(line, scaled(ui, 3), 0);
    lv_obj_set_style_line_color(line, color, 0);
    lv_obj_set_style_line_rounded(line, true, 0);
    lv_obj_set_pos(line, x, y);
}

static void make_arrow(tutorial_ui_t *ui, lv_obj_t *parent, arrow_dir_t dir,
                       int x, int y, int s)
{
    make_arrow_color(ui, parent, dir, x, y, s, COL_ACCENT);
}

/* ---------------- 首页目录 & 应用子目录 ---------------- */

static void make_hline(lv_obj_t *parent, int x, int y, int w, lv_color_t col)
{
    lv_obj_t *line = lv_obj_create(parent);
    lv_obj_remove_style_all(line);
    lv_obj_set_pos(line, x, y);
    lv_obj_set_size(line, w, 1);
    lv_obj_set_style_bg_color(line, col, 0);
    lv_obj_set_style_bg_opa(line, LV_OPA_COVER, 0);
}

static void build_header_bar_ex(tutorial_ui_t *ui, const char *crumb,
                                const char *badge, const char *title_text)
{
    const int w = ui->platform->width;
    const int top_h = scaled(ui, 27);
    const int x = scaled(ui, 12);

    /* 1. 独立顶栏：路径与标题彻底分离（中性深底 + 1px 底分界线） */
    lv_obj_t *bar = lv_obj_create(ui->page);
    lv_obj_remove_style_all(bar);
    lv_obj_set_pos(bar, 0, 0);
    lv_obj_set_size(bar, w, top_h);
    lv_obj_set_style_bg_color(bar, COL_CHROME, 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
    make_hline(ui->page, 0, top_h, w, COL_RULE);

    if (crumb && crumb[0]) {
        lv_obj_t *cr = make_label(bar, crumb, ui->font_micro, COL_MUTED);
        int max_cw = w - scaled(ui, (badge && badge[0]) ? 64 : 24);
        lv_obj_set_width(cr, max_cw);
        lv_label_set_long_mode(cr, LV_LABEL_LONG_DOT);
        lv_obj_set_pos(cr, x, scaled(ui, 6));
    }
    if (badge && badge[0]) {
        lv_obj_t *bg = make_label(bar, badge, ui->font_micro, COL_DIM);
        lv_obj_align(bg, LV_ALIGN_RIGHT_MID, -x, 0);
    }

    /* 2. 标题区：纯白衬线无装饰竖条/彩线，仅一条中性 1px 分界线 */
    lv_obj_t *title = make_label(ui->page, title_text, ui->font_title, COL_TEXT);
    lv_obj_set_width(title, w - 2 * x);
    lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
    lv_obj_set_pos(title, x, scaled(ui, 38));

    make_hline(ui->page, 0, scaled(ui, 75), w, COL_RULE);
}

static void build_header_bar(tutorial_ui_t *ui, const char *crumb, const char *title_text)
{
    build_header_bar_ex(ui, crumb, NULL, title_text);
}

static void draw_menu_card(tutorial_ui_t *ui, int y, int h, bool selected,
                           const char *title, const char *sub, const char *badge)
{
    const int w = ui->platform->width;
    const int x = scaled(ui, 14);
    const int cw = w - 2 * x;

    lv_obj_t *card = lv_obj_create(ui->page);
    lv_obj_remove_style_all(card);
    lv_obj_set_pos(card, x, y);
    lv_obj_set_size(card, cw, h);
    lv_obj_set_style_bg_color(card, selected ? COL_CARD_HI : COL_CARD, 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(card, scaled(ui, 8), 0);
    lv_obj_set_style_border_width(card, selected ? scaled(ui, 2) : 1, 0);
    lv_obj_set_style_border_color(card, selected ? COL_ACCENT : COL_BORDER, 0);
    lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    if (selected) {
        lv_obj_t *bar = lv_obj_create(card);
        lv_obj_remove_style_all(bar);
        lv_obj_set_pos(bar, 0, scaled(ui, 8));
        lv_obj_set_size(bar, scaled(ui, 4), h - scaled(ui, 16));
        lv_obj_set_style_bg_color(bar, COL_ACCENT, 0);
        lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(bar, scaled(ui, 2), 0);
    }

    int tx = scaled(ui, 14);
    int badge_w = scaled(ui, 56);
    lv_obj_t *tl = make_label(card, title, ui->font_body, selected ? COL_TEXT : COL_TEXT);
    lv_obj_set_width(tl, cw - tx - badge_w - scaled(ui, 8));
    lv_label_set_long_mode(tl, LV_LABEL_LONG_DOT);
    lv_obj_set_pos(tl, tx, scaled(ui, 8));

    if (sub && sub[0]) {
        lv_obj_t *sl = make_label(card, sub, ui->font_small, COL_MUTED);
        lv_obj_set_width(sl, cw - tx - scaled(ui, 12));
        lv_label_set_long_mode(sl, LV_LABEL_LONG_DOT);
        lv_obj_set_pos(sl, tx, h - scaled(ui, 25));
    }

    if (badge && badge[0]) {
        lv_obj_t *bl = make_label(card, badge, ui->font_small,
                                  selected ? COL_ACCENT : COL_MUTED);
        lv_obj_align(bl, LV_ALIGN_TOP_RIGHT, -scaled(ui, 10), scaled(ui, 10));
    }
}

static void build_dir_screen(tutorial_ui_t *ui)
{
    const guide_dir_t *dir = guide_nav_current_dir(&ui->nav);
    if (!dir)
        return;
    int sel = guide_nav_current_sel(&ui->nav);

    char crumb[160];
    if (ui->nav.depth == 0) {
        snprintf(crumb, sizeof(crumb), "%s", dir->subtitle ? dir->subtitle : "");
    } else {
        guide_nav_breadcrumb(&ui->nav, crumb, sizeof(crumb), false);
    }
    build_header_bar(ui, crumb, dir->title ? dir->title : "目录");

    int count = (int)dir->entry_count;
    int max_vis = (count <= 4) ? 4 : 8;
    int card_h = (count <= 4) ? scaled(ui, 96) : scaled(ui, 56);
    int gap = (count <= 4) ? scaled(ui, 12) : scaled(ui, 6);
    int y = (count <= 4) ? scaled(ui, 92) : scaled(ui, 82);

    int first = 0;
    if (count > max_vis && sel >= max_vis)
        first = sel - max_vis + 1;
    int end = first + max_vis;
    if (end > count)
        end = count;

    for (int i = first; i < end; ++i) {
        const guide_entry_t *e = &dir->entries[i];
        char badge[24];
        if (e->kind == GUIDE_ENTRY_DIR && e->dir) {
            if (dir->slug && strcmp(dir->slug, "root") == 0 && e->slug &&
                strcmp(e->slug, "apps") == 0) {
                snprintf(badge, sizeof(badge), "%zu 应用", e->dir->entry_count);
            } else {
                snprintf(badge, sizeof(badge), "目录 %zu", e->dir->entry_count);
            }
        } else {
            snprintf(badge, sizeof(badge), "%zu 页", e->page_count);
        }
        draw_menu_card(ui, y, card_h, i == sel, e->title, e->subtitle, badge);
        y += card_h + gap;
    }

    if (ui->nav.depth == 0) {
        lv_obj_t *foot = make_label(ui->page,
            "按目录浏览：基础入门 / 进阶拓扑与快捷键",
            ui->font_small, COL_MUTED);
        lv_obj_set_style_text_align(foot, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_width(foot, ui->platform->width - scaled(ui, 24));
        lv_obj_align(foot, LV_ALIGN_BOTTOM_MID, 0, -scaled(ui, 10));
    } else if (dir->subtitle && dir->subtitle[0] && count <= 4) {
        lv_obj_t *foot = make_label(ui->page,
            ui->nav.return_mode ? "选「基础入门」快速上手 · 「进阶」查全部快捷键"
                                : "4 返回上级目录",
            ui->font_small, COL_MUTED);
        lv_obj_set_style_text_align(foot, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_width(foot, ui->platform->width - scaled(ui, 24));
        lv_obj_align(foot, LV_ALIGN_BOTTOM_MID, 0, -scaled(ui, 10));
    }
}

/* ---------------- 按键位置页 ---------------- */

static void build_page_keymap(tutorial_ui_t *ui)
{
    const int w = ui->platform->width, h = ui->platform->height;
    const int arrow = scaled(ui, 20);

    lv_obj_t *title = make_label(ui->page, "欢迎使用\n电子通行证", ui->font_title, COL_ACCENT);
    lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_CENTER, 0);
    if (ui->is_720) lv_obj_align(title, LV_ALIGN_CENTER, 0, scaled(ui, 96));
    else lv_obj_align(title, LV_ALIGN_TOP_RIGHT, -scaled(ui, 16), scaled(ui, 20));

    lv_obj_t *go = make_label(ui->page,
                              ui->nav.first_boot ? "按 KEY_3 继续\n按 KEY_4 跳过引导"
                                                 : "按 KEY_3 下一页\n按 KEY_4 返回目录",
                              ui->font_body, COL_TEXT);
    lv_obj_set_style_text_align(go, LV_TEXT_ALIGN_CENTER, 0);
    if (ui->is_720) lv_obj_align(go, LV_ALIGN_CENTER, 0, scaled(ui, 160));
    else lv_obj_align(go, LV_ALIGN_TOP_RIGHT, -scaled(ui, 24), scaled(ui, 118));

    if (!ui->is_720) {
        make_arrow(ui, ui->page, ARROW_UP_LEFT, scaled(ui, 4), scaled(ui, 2), arrow);
        lv_obj_t *l = make_label(ui->page, "KEY_1  上翻", ui->font_body, COL_TEXT);
        lv_obj_set_pos(l, scaled(ui, 32), scaled(ui, 2));

        static const struct { const char *text; int center; } rows[] = {
            { "KEY_2  下翻", 34 }, { "KEY_3  确定", 127 },
            { "KEY_4  退出", 220 }, { "刷机", 313 },
        };
        for (size_t i = 0; i < sizeof(rows) / sizeof(rows[0]); i++) {
            int c = scaled(ui, rows[i].center);
            make_arrow(ui, ui->page, ARROW_LEFT, scaled(ui, 4), c - arrow / 2, arrow);
            l = make_label(ui->page, rows[i].text, ui->font_body, COL_TEXT);
            int ly = c - scaled(ui, 12);
            int min_ly = scaled(ui, 28);
            lv_obj_set_pos(l, scaled(ui, 32), ly < min_ly ? min_ly : ly);
        }

        make_arrow_color(ui, ui->page, ARROW_LEFT, scaled(ui, 4),
                         scaled(ui, 451) - arrow / 2, arrow, COL_MUTED);
        l = make_label(ui->page, "SD 卡槽", ui->font_body, COL_MUTED);
        lv_obj_set_pos(l, scaled(ui, 32), scaled(ui, 451) - scaled(ui, 12));

        make_arrow(ui, ui->page, ARROW_DOWN_LEFT, scaled(ui, 4), h - scaled(ui, 56), arrow);
        lv_obj_t *pw = make_label(ui->page, "电源", ui->font_body, COL_TEXT);
        lv_obj_set_pos(pw, scaled(ui, 32), h - scaled(ui, 58));
    } else {
        static const struct { const char *text; int center; } rows[] = {
            { "电源", 46 }, { "上翻  KEY_1", 133 }, { "下翻  KEY_2", 196 },
            { "确定  KEY_3", 256 }, { "退出/刷机  KEY_4", 308 },
        };
        for (size_t i = 0; i < sizeof(rows) / sizeof(rows[0]); i++) {
            int y = scaled(ui, rows[i].center) - arrow / 2;
            make_arrow(ui, ui->page, ARROW_RIGHT, w - arrow - scaled(ui, 4), y, arrow);
            lv_obj_t *l = make_label(ui->page, rows[i].text, ui->font_body, COL_TEXT);
            lv_obj_update_layout(l);
            lv_obj_set_pos(l, w - scaled(ui, 32) - lv_obj_get_width(l), y - scaled(ui, 2));
        }
    }

    lv_obj_t *note = make_label(ui->page,
        "KEY_1 上一项  KEY_2 下一项\n"
        "KEY_3 确定/进入  KEY_4 退出/返回\n"
        "长按 KEY_3 常用于打开上下文菜单。",
        ui->font_small, COL_MUTED);
    lv_obj_set_style_text_align(note, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(note, w - scaled(ui, 100));
    lv_obj_align(note, LV_ALIGN_BOTTOM_RIGHT, -scaled(ui, 6), -scaled(ui, 6));
}

/* ---------------- 设备自检页 ---------------- */

static void update_summary(tutorial_ui_t *ui)
{
    if (!ui->summary) return;
    ve_check_status_t s = atomic_load(&ui->ve.status);
    if (s == VE_CHECK_PENDING) {
        lv_label_set_text(ui->summary, "环境检测中…");
        lv_obj_set_style_text_color(ui->summary, COL_MUTED, 0);
    } else if (ui->warn_static || s != VE_CHECK_OK) {
        lv_label_set_text(ui->summary, "环境检查和预期不一致，程序可能无法正常运行。");
        lv_obj_set_style_text_color(ui->summary, COL_WARN, 0);
    } else {
        lv_label_set_text(ui->summary, "环境检测通过");
        lv_obj_set_style_text_color(ui->summary, COL_OK, 0);
    }
}

static void ve_show_result(tutorial_ui_t *ui)
{
    if (!ui->ve_value) return;
    switch (atomic_load(&ui->ve.status)) {
    case VE_CHECK_OK:
        lv_label_set_text(ui->ve_value, "OK");
        lv_obj_set_style_text_color(ui->ve_value, COL_OK, 0);
        break;
    case VE_CHECK_DEFECTIVE:
        lv_label_set_text(ui->ve_value, "WARNING");
        lv_obj_set_style_text_color(ui->ve_value, COL_WARN, 0);
        break;
    case VE_CHECK_UNKNOWN:
        lv_label_set_text(ui->ve_value, "WARNING (UNKNOWN)");
        lv_obj_set_style_text_color(ui->ve_value, COL_WARN, 0);
        break;
    default:
        return;
    }
    lv_label_set_text(ui->ve_detail, ui->ve.detail);
    update_summary(ui);
    ui->ve_shown = true;
}

static int selftest_row(tutorial_ui_t *ui, int x, int y, const char *caption,
                        const char *value, lv_color_t color)
{
    lv_obj_t *l = make_label(ui->page, caption, ui->font_small, COL_MUTED);
    lv_obj_set_pos(l, x, y);
    l = make_label(ui->page, value, ui->font_body, color);
    lv_obj_set_pos(l, x + scaled(ui, 100), y - scaled(ui, 4));
    return y + scaled(ui, 42);
}

static void build_page_selftest(tutorial_ui_t *ui)
{
    const int w = ui->platform->width, h = ui->platform->height;
    const int x = scaled(ui, 18);
    int y = scaled(ui, 16);
    ui->warn_static = false;

    lv_obj_t *title = make_label(ui->page, "设备环境自检", ui->font_title, COL_ACCENT);
    lv_obj_set_pos(title, x, y);
    y += scaled(ui, 56);

    char model[96];
    bool model_ok = sysinfo_read_model(model, sizeof(model));
    if (!model_ok) { strcpy(model, "读取失败   WARNING"); ui->warn_static = true; }
    y = selftest_row(ui, x, y, "设备版本", model, model_ok ? COL_TEXT : COL_WARN);

    char text[64];
    bool screen_ok = (w == 360 && h == 640) || (w == 720 && h == 1280);
    if (screen_ok) snprintf(text, sizeof(text), "%dp (%dx%d)", w, w, h);
    else snprintf(text, sizeof(text), "%dx%d   WARNING", w, h);
    if (!screen_ok) ui->warn_static = true;
    y = selftest_row(ui, x, y, "机种类型", text, screen_ok ? COL_TEXT : COL_WARN);

    sysinfo_boot_t boot = sysinfo_read_boot_source();
    bool boot_ok = boot != SYSINFO_BOOT_UNKNOWN;
    if (!boot_ok) ui->warn_static = true;
    y = selftest_row(ui, x, y, "启动方式",
                     boot == SYSINFO_BOOT_NAND ? "NAND" :
                     boot == SYSINFO_BOOT_SD ? "SD 卡" : "未知   WARNING",
                     boot_ok ? COL_TEXT : COL_WARN);

    unsigned mb = 0, cma_mb = 0;
    bool ram_ok = sysinfo_read_memory_mb(&mb) && sysinfo_mem_is_expected(mb);
    bool cma_ok = sysinfo_read_cma_mb(&cma_mb) && sysinfo_cma_is_expected(cma_mb);
    bool mem_ok = ram_ok && cma_ok;
    {
        char ram_txt[24], cma_txt[24];
        if (mb) snprintf(ram_txt, sizeof(ram_txt), "%uM", mb);
        else strcpy(ram_txt, "读取失败");
        if (cma_mb) snprintf(cma_txt, sizeof(cma_txt), "CMA %uM", cma_mb);
        else strcpy(cma_txt, "无 CMA");
        snprintf(text, sizeof(text), "%s / %s   %s", ram_txt, cma_txt,
                 mem_ok ? "OK" : "WARNING");
    }
    if (!mem_ok) ui->warn_static = true;
    y = selftest_row(ui, x, y, "实际内存", text, mem_ok ? COL_OK : COL_WARN);

    storage_info_t st;
    storage_probe(&st);
    {
        const char *nand_val = "未检出";
        lv_color_t nand_color = COL_WARN;
        if (st.nand_name[0]) { nand_val = st.nand_name; nand_color = COL_TEXT; }
        else if (st.nand_present) { nand_val = "已检出"; nand_color = COL_TEXT; }
        lv_obj_t *l = make_label(ui->page, "NAND", ui->font_small, COL_MUTED);
        lv_obj_set_pos(l, x, y);
        l = make_label(ui->page, nand_val, ui->font_body, nand_color);
        lv_obj_set_pos(l, x + scaled(ui, 100), y - scaled(ui, 4));
    }
    if (st.nand_present) {
        char det[80];
        lv_color_t dc = COL_MUTED;
        if (st.ubi_ok) {
            snprintf(det, sizeof(det), "已知坏块 %d，还可容纳 %d 块",
                     st.ubi_bad, st.ubi_reserved);
            if (st.ubi_bad > 0 || st.ubi_reserved == 0) dc = COL_WARN;
        } else {
            strcpy(det, "UBI 卷信息读取失败");
            dc = COL_WARN;
        }
        lv_obj_t *l = make_label(ui->page, det, ui->font_small, dc);
        lv_obj_set_width(l, w - 2 * x);
        lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
        lv_obj_set_pos(l, x, y + scaled(ui, 28));
        y += scaled(ui, 72);
    } else {
        y += scaled(ui, 42);
    }

    if (st.sd_present) {
        storage_format_size(st.sd_bytes, text, sizeof(text));
        y = selftest_row(ui, x, y, "SD 卡", text, COL_TEXT);
    } else {
        y = selftest_row(ui, x, y, "SD 卡", "未插入", COL_MUTED);
    }

    lv_obj_t *l = make_label(ui->page, "视频解码器", ui->font_small, COL_MUTED);
    lv_obj_set_pos(l, x, y);
    ui->ve_value = make_label(ui->page, "检测中…", ui->font_body, COL_TEXT);
    lv_obj_set_pos(ui->ve_value, x + scaled(ui, 100), y - scaled(ui, 4));
    y += scaled(ui, 38);
    ui->ve_detail = make_label(ui->page, "", ui->font_small, COL_MUTED);
    lv_obj_set_width(ui->ve_detail, w - 2 * x);
    lv_label_set_long_mode(ui->ve_detail, LV_LABEL_LONG_WRAP);
    lv_obj_set_pos(ui->ve_detail, x, y);
    y += scaled(ui, 56);

    ui->summary = make_label(ui->page, "", ui->font_body, COL_MUTED);
    lv_obj_set_width(ui->summary, w - 2 * x);
    lv_label_set_long_mode(ui->summary, LV_LABEL_LONG_WRAP);
    lv_obj_set_pos(ui->summary, x, y);

    if (!ui->ve_started) {
        ui->ve_started = true;
        ve_check_start(&ui->ve);
    }
    ui->ve_shown = false;
    ve_show_result(ui);
    update_summary(ui);
}

/* ---------------- 截图页 & 卡片图文页 ---------------- */

static int render_structured_body(tutorial_ui_t *ui, lv_obj_t *parent,
                                  const char *body, int start_y, bool compact)
{
    if (!body || !body[0])
        return start_y;

    const int w = ui->platform->width;
    const int pad_x = scaled(ui, 12);
    const int full_w = w - 2 * pad_x;
    const int key_x = scaled(ui, 16);
    const int key_w = scaled(ui, 92);
    const int desc_x = scaled(ui, 112);
    const int desc_w = w - desc_x - pad_x;
    const int row_gap = compact ? scaled(ui, 4) : scaled(ui, 6);
    const lv_font_t *f_body = ui->font_small;
    const lv_font_t *f_note = ui->font_micro;

    int y = start_y;
    const char *p = body;
    char line[512];

    while (*p) {
        const char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        if (len >= sizeof(line))
            len = sizeof(line) - 1;
        memcpy(line, p, len);
        line[len] = '\0';
        p = nl ? (nl + 1) : (p + len);

        if (len == 0) {
            y += scaled(ui, 8);
            continue;
        }

        /* "-" -> subtle horizontal divider */
        if (strcmp(line, "-") == 0) {
            y += scaled(ui, 5);
            make_hline(parent, pad_x, y, full_w, COL_RULE_S);
            y += scaled(ui, 10);
            continue;
        }

        /* "@章节标题" -> calm primary blue section header */
        if (line[0] == '@') {
            if (y > start_y + scaled(ui, 4))
                y += scaled(ui, 4);
            lv_obj_t *sl = make_label(parent, line + 1, f_body, COL_ACCENT);
            lv_obj_set_width(sl, full_w);
            lv_label_set_long_mode(sl, LV_LABEL_LONG_WRAP);
            lv_obj_set_pos(sl, pad_x, y);
            lv_obj_update_layout(sl);
            y += lv_obj_get_height(sl) + scaled(ui, 7);
            continue;
        }

        /* ">|说明" -> muted secondary lead/note line */
        if (line[0] == '>' && line[1] == '|') {
            lv_obj_t *nlbl = make_label(parent, line + 2, f_note, COL_MUTED);
            lv_label_set_recolor(nlbl, true);
            lv_obj_set_width(nlbl, full_w);
            lv_label_set_long_mode(nlbl, LV_LABEL_LONG_WRAP);
            lv_obj_set_style_text_line_space(nlbl, scaled(ui, 3), 0);
            lv_obj_set_pos(nlbl, pad_x, y);
            lv_obj_update_layout(nlbl);
            y += lv_obj_get_height(nlbl) + scaled(ui, compact ? 8 : 10);
            continue;
        }

        /* "[N|C|W|R]|键名|说明[|副行]" -> indented two-column KV row */
        if ((line[0] == 'N' || line[0] == 'C' || line[0] == 'W' || line[0] == 'R') &&
            line[1] == '|') {
            lv_color_t kcol = line[0] == 'C' ? COL_ACCENT
                            : line[0] == 'W' ? COL_LONG
                            : line[0] == 'R' ? COL_DANGER
                            : COL_TEXT;
            char *ktxt = line + 2;
            char *sep1 = strchr(ktxt, '|');
            if (sep1) {
                *sep1 = '\0';
                char *dtxt = sep1 + 1;
                char *sep2 = strchr(dtxt, '|');
                char *subtxt = NULL;
                if (sep2) {
                    *sep2 = '\0';
                    subtxt = sep2 + 1;
                }
                lv_obj_t *kl = make_label(parent, ktxt, f_body, kcol);
                lv_obj_set_width(kl, key_w);
                lv_label_set_long_mode(kl, LV_LABEL_LONG_DOT);
                lv_obj_set_pos(kl, key_x, y);

                lv_obj_t *dl = make_label(parent, dtxt, f_body, COL_TEXT);
                lv_label_set_recolor(dl, true);
                lv_obj_set_width(dl, desc_w);
                lv_label_set_long_mode(dl, LV_LABEL_LONG_WRAP);
                lv_obj_set_style_text_line_space(dl, scaled(ui, 2), 0);
                lv_obj_set_pos(dl, desc_x, y);
                lv_obj_update_layout(dl);
                int row_h = lv_obj_get_height(dl);
                lv_obj_update_layout(kl);
                if (lv_obj_get_height(kl) > row_h)
                    row_h = lv_obj_get_height(kl);
                y += row_h + (subtxt ? scaled(ui, 2) : row_gap);

                if (subtxt && subtxt[0]) {
                    lv_obj_t *sl = make_label(parent, subtxt, f_note, COL_MUTED);
                    lv_obj_set_width(sl, desc_w);
                    lv_label_set_long_mode(sl, LV_LABEL_LONG_WRAP);
                    lv_obj_set_style_text_line_space(sl, scaled(ui, 2), 0);
                    lv_obj_set_pos(sl, desc_x, y);
                    lv_obj_update_layout(sl);
                    y += lv_obj_get_height(sl) + row_gap;
                }
                continue;
            }
        }

        /* Fallback: plain indented text */
        lv_obj_t *pl = make_label(parent, line, f_body, COL_TEXT);
        lv_label_set_recolor(pl, true);
        lv_obj_set_width(pl, full_w - scaled(ui, 4));
        lv_label_set_long_mode(pl, LV_LABEL_LONG_WRAP);
        lv_obj_set_style_text_line_space(pl, scaled(ui, 4), 0);
        lv_obj_set_pos(pl, key_x, y);
        lv_obj_update_layout(pl);
        y += lv_obj_get_height(pl) + row_gap;
    }
    return y;
}

static lv_obj_t *create_body_scroll(tutorial_ui_t *ui, int top_y)
{
    const int w = ui->platform->width;
    const int foot_h = scaled(ui, 36);
    int h = ui->platform->height - foot_h - top_y;
    if (h < scaled(ui, 40))
        h = scaled(ui, 40);

    lv_obj_t *sc = lv_obj_create(ui->page);
    lv_obj_remove_style_all(sc);
    lv_obj_set_pos(sc, 0, top_y);
    lv_obj_set_size(sc, w, h);
    lv_obj_set_scroll_dir(sc, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(sc, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_bg_color(sc, COL_ACCENT, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(sc, LV_OPA_60, LV_PART_SCROLLBAR);
    lv_obj_set_style_width(sc, scaled(ui, 3), LV_PART_SCROLLBAR);
    lv_obj_set_style_pad_right(sc, scaled(ui, 2), LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(sc, scaled(ui, 2), LV_PART_SCROLLBAR);
    lv_obj_set_style_pad_bottom(sc, scaled(ui, 12), 0);
    lv_obj_remove_flag(sc, LV_OBJ_FLAG_SCROLL_ELASTIC | LV_OBJ_FLAG_SCROLL_MOMENTUM);
    ui->body_scroll = sc;
    return sc;
}

static void finish_body_scroll(tutorial_ui_t *ui, int content_h)
{
    if (!ui->body_scroll) {
        ui->scroll_max = 0;
        return;
    }
    lv_obj_t *spacer = lv_obj_create(ui->body_scroll);
    lv_obj_remove_style_all(spacer);
    lv_obj_set_pos(spacer, 0, content_h);
    lv_obj_set_size(spacer, 1, scaled(ui, 8));
    lv_obj_update_layout(ui->body_scroll);
    int max_y = (int)lv_obj_get_scroll_bottom(ui->body_scroll);
    ui->scroll_max = max_y > 0 ? max_y : 0;
    ui->scroll_pos = 0.0f;
    ui->scroll_dir = 1;
    ui->auto_scroll = false;
    ui->scroll_pause_until = 0;
    ui->scroll_last_ms = 0;
}

static void update_deck_hint(tutorial_ui_t *ui, const guide_page_t *pg)
{
    if (ui->scroll_max > 0) {
        lv_label_set_text(ui->hint, ui->auto_scroll
            ? "1/2 翻页 · 3 停止滚动 · 4 目录"
            : "1/2 翻页 · 3 自动滚动 · 4 目录");
    } else if (pg && pg->keys_tip && pg->keys_tip[0]) {
        lv_label_set_text(ui->hint, pg->keys_tip);
    } else if (ui->nav.first_boot) {
        lv_label_set_text(ui->hint, "1/2 翻页 · 4 跳过引导");
    } else {
        lv_label_set_text(ui->hint, "1/2 翻页 · 4 返回目录");
    }
}

static void build_shot_page(tutorial_ui_t *ui, const char *crumb,
                            const char *badge, const guide_page_t *pg)
{
    const int w = ui->platform->width;
    build_header_bar_ex(ui, crumb ? crumb : "", badge, pg->title);

    int top_y = scaled(ui, 89);
    int img_w = scaled(ui, 180);
    int img_h = img_w * ui->platform->height / w;
    lv_draw_buf_t *buf = load_shot_lazy(ui, pg->shot_name);
    int text_y = scaled(ui, 76);
    if (buf) {
        lv_obj_t *img = lv_image_create(ui->page);
        lv_image_set_src(img, buf);
        lv_obj_set_style_border_width(img, 1, 0);
        lv_obj_set_style_border_color(img, COL_RULE, 0);
        lv_obj_align(img, LV_ALIGN_TOP_MID, 0, top_y);
        int rule_y = top_y + img_h + scaled(ui, 12);
        make_hline(ui->page, 0, rule_y, w, COL_RULE);
        text_y = rule_y + 1;
    }

    lv_obj_t *sc = create_body_scroll(ui, text_y);
    int end_y = render_structured_body(ui, sc, pg->body, scaled(ui, 10), true);
    finish_body_scroll(ui, end_y);
}

static void build_card_page(tutorial_ui_t *ui, const char *crumb,
                            const char *badge, const guide_page_t *pg)
{
    build_header_bar_ex(ui, crumb ? crumb : "", badge, pg->title);
    lv_obj_t *sc = create_body_scroll(ui, scaled(ui, 76));
    int y = scaled(ui, 16);
    if (pg->summary && pg->summary[0]) {
        lv_obj_t *sl = make_label(sc, pg->summary, ui->font_micro, COL_MUTED);
        lv_obj_set_width(sl, ui->platform->width - scaled(ui, 24));
        lv_label_set_long_mode(sl, LV_LABEL_LONG_WRAP);
        lv_obj_set_pos(sl, scaled(ui, 12), y);
        lv_obj_update_layout(sl);
        y += lv_obj_get_height(sl) + scaled(ui, 10);
        make_hline(sc, scaled(ui, 12), y, ui->platform->width - scaled(ui, 24), COL_RULE_S);
        y += scaled(ui, 14);
    }
    int end_y = render_structured_body(ui, sc, pg->body, y, false);
    finish_body_scroll(ui, end_y);
}

/* ---------------- 关于与二维码页 ---------------- */

static void build_page_community(tutorial_ui_t *ui)
{
    lv_obj_t *title = make_label(ui->page,
        "在线管理设备、下载 APP、\n查看源码与更新日志…",
        ui->font_body, COL_TEXT);
    lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, scaled(ui, 24));

    lv_obj_t *scan = make_label(ui->page, "请扫描下方二维码", ui->font_title, COL_ACCENT);
    lv_obj_align(scan, LV_ALIGN_TOP_MID, 0, scaled(ui, 98));

    int qr_size = scaled(ui, 190);
    int pad = scaled(ui, 12);
    lv_obj_t *panel = lv_obj_create(ui->page);
    lv_obj_set_size(panel, qr_size + 2 * pad, qr_size + 2 * pad);
    lv_obj_set_style_bg_color(panel, lv_color_white(), 0);
    lv_obj_set_style_border_width(panel, 0, 0);
    lv_obj_set_style_radius(panel, scaled(ui, 6), 0);
    lv_obj_set_style_pad_all(panel, pad, 0);
    lv_obj_align(panel, LV_ALIGN_CENTER, 0, scaled(ui, 26));

    lv_obj_t *qr = lv_qrcode_create(panel);
    lv_qrcode_set_size(qr, qr_size);
    lv_qrcode_set_dark_color(qr, lv_color_black());
    lv_qrcode_set_light_color(qr, lv_color_white());
    lv_qrcode_update(qr, COMMUNITY_URL, (uint32_t)strlen(COMMUNITY_URL));
    lv_obj_center(qr);

    lv_obj_t *url = make_label(ui->page, COMMUNITY_URL, ui->font_body, COL_TEXT);
    lv_obj_align(url, LV_ALIGN_CENTER, 0, scaled(ui, 158));

    lv_obj_t *done = make_label(ui->page,
        "ArkEPass-Rev v0.6 · 开源自由硬件与软件\n按 KEY_4 返回目录",
        ui->font_small, COL_MUTED);
    lv_obj_set_style_text_align(done, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(done, LV_ALIGN_BOTTOM_MID, 0, -scaled(ui, 8));
}

/* ---------------- 页面切换 ---------------- */

static void build_page(tutorial_ui_t *ui)
{
    ui->ve_value = ui->ve_detail = ui->summary = NULL;
    ui->body_scroll = NULL;
    ui->auto_scroll = false;
    ui->scroll_max = 0;
    ui->scroll_pos = 0.0f;
    ui->scroll_dir = 1;
    ui->scroll_pause_until = 0;
    ui->scroll_last_ms = 0;
    ui->arrow_count = 0;
    lv_obj_clean(ui->page);

    char pageno[40];
    if (!ui->nav.in_deck) {
        const guide_dir_t *dir = guide_nav_current_dir(&ui->nav);
        int sel = guide_nav_current_sel(&ui->nav);
        build_dir_screen(ui);
        snprintf(pageno, sizeof(pageno), "%d / %zu",
                 sel + 1, dir ? dir->entry_count : 0u);
        if (ui->nav.return_mode && ui->nav.depth <= ui->nav.entry_depth)
            lv_label_set_text(ui->hint, "1/2 选择 · 3 进入 · 4 返回应用");
        else if (ui->nav.depth == 0)
            lv_label_set_text(ui->hint, "1/2 选择 · 3 打开 · 4 退出");
        else
            lv_label_set_text(ui->hint, "1/2 选择 · 3 打开 · 4 上级");
        lv_label_set_text(ui->pageno, pageno);
        return;
    }

    const guide_entry_t *deck = ui->nav.active_deck;
    if (!deck || ui->nav.page_index < 0 ||
        (size_t)ui->nav.page_index >= deck->page_count) {
        return;
    }
    char crumb[160];
    const guide_dir_t *parent = guide_nav_current_dir(&ui->nav);
    if (parent && ui->nav.depth > 0 && parent->title)
        snprintf(crumb, sizeof(crumb), "快速上手 / %s / %s", parent->title, deck->title);
    else
        snprintf(crumb, sizeof(crumb), "快速上手 / %s", deck->title ? deck->title : "");

    const char *badge = NULL;
    if (deck->slug && strstr(deck->slug, ":adv")) badge = "进阶";
    else if (deck->slug && strstr(deck->slug, ":intro")) badge = "入门";

    const guide_page_t *pg = &deck->pages[ui->nav.page_index];
    switch (pg->kind) {
    case GUIDE_KIND_KEYMAP:    build_page_keymap(ui); break;
    case GUIDE_KIND_SELFTEST:  build_page_selftest(ui); break;
    case GUIDE_KIND_SHOT:      build_shot_page(ui, crumb, badge, pg); break;
    case GUIDE_KIND_CARD:      build_card_page(ui, crumb, badge, pg); break;
    case GUIDE_KIND_COMMUNITY: build_page_community(ui); break;
    }

    snprintf(pageno, sizeof(pageno), "%d / %zu",
             ui->nav.page_index + 1, deck->page_count);
    lv_label_set_text(ui->pageno, pageno);
    update_deck_hint(ui, pg);
}

static void refresh_screen(tutorial_ui_t *ui, bool fade)
{
    if (fade)
        tutorial_platform_overlay_fade(ui->platform, 0, 255, FADE_MS);
    build_page(ui);
    if (fade) {
        lv_refr_now(NULL);
        tutorial_platform_overlay_fade(ui->platform, 255, 0, FADE_MS);
    }
}

tutorial_ui_t *tutorial_ui_create_ex(tutorial_platform_t *platform,
                                     const tutorial_ui_opts_t *opts)
{
    tutorial_ui_t *ui = calloc(1, sizeof(*ui));
    if (!ui) return NULL;
    ui->platform = platform;
    ui->is_720 = platform->width >= 720;

    ssize_t n = readlink("/proc/self/exe", ui->base_dir, sizeof(ui->base_dir) - 1);
    if (n > 0) {
        ui->base_dir[n] = '\0';
        char *slash = strrchr(ui->base_dir, '/');
        if (slash) *slash = '\0';
    }
    char probe[224];
    snprintf(probe, sizeof(probe), "%s/assets", ui->base_dir);
    if (n <= 0 || access(probe, F_OK) != 0) {
        if (!getcwd(ui->base_dir, sizeof(ui->base_dir))) strcpy(ui->base_dir, ".");
    }

    ui->font_title = load_font(EPASS_FONT_TITLE, scaled(ui, 24));
    ui->font_body = load_font(EPASS_FONT_BODY, scaled(ui, 18));
    ui->font_small = load_font(EPASS_FONT_BODY, scaled(ui, 14));
    ui->font_micro = load_font(EPASS_FONT_BODY, scaled(ui, 12));
    if (!ui->font_title || !ui->font_body || !ui->font_small || !ui->font_micro) {
        tutorial_ui_destroy(ui);
        return NULL;
    }

    guide_nav_init(&ui->nav,
                   opts ? opts->first_boot : false,
                   opts ? opts->topic : NULL,
                   opts ? opts->return_mode : false);

    ui->root = lv_screen_active();
    lv_obj_set_style_bg_color(ui->root, COL_BG, 0);
    lv_obj_set_style_text_font(ui->root, ui->font_body, 0);
    tutorial_platform_overlay_fill(platform, lv_color_to_u16(COL_BG));

    int foot_h = scaled(ui, 36);
    ui->page = lv_obj_create(ui->root);
    lv_obj_remove_style_all(ui->page);
    lv_obj_set_size(ui->page, platform->width, platform->height - foot_h);
    lv_obj_set_pos(ui->page, 0, 0);

    lv_obj_t *foot = lv_obj_create(ui->root);
    lv_obj_remove_style_all(foot);
    lv_obj_set_size(foot, platform->width, foot_h);
    lv_obj_set_pos(foot, 0, platform->height - foot_h);
    lv_obj_set_style_bg_color(foot, COL_CHROME, 0);
    lv_obj_set_style_bg_opa(foot, LV_OPA_COVER, 0);
    make_hline(ui->root, 0, platform->height - foot_h, platform->width, COL_RULE);

    ui->hint = lv_label_create(foot);
    lv_obj_set_style_text_font(ui->hint, ui->font_micro, 0);
    lv_obj_set_style_text_color(ui->hint, COL_MUTED, 0);
    lv_obj_align(ui->hint, LV_ALIGN_LEFT_MID, scaled(ui, 12), 0);

    ui->pageno = lv_label_create(foot);
    lv_obj_set_style_text_font(ui->pageno, ui->font_micro, 0);
    lv_obj_set_style_text_color(ui->pageno, COL_MUTED, 0);
    lv_obj_align(ui->pageno, LV_ALIGN_RIGHT_MID, -scaled(ui, 12), 0);

    build_page(ui);
    return ui;
}

tutorial_ui_t *tutorial_ui_create(tutorial_platform_t *platform)
{
    tutorial_ui_opts_t opts = { .first_boot = false, .topic = NULL, .return_mode = false };
    return tutorial_ui_create_ex(platform, &opts);
}

void tutorial_ui_handle_key(tutorial_ui_t *ui, tutorial_key_t key)
{
    /* Inside content pages: KEY_3 toggles slow back-and-forth auto-scroll only;
     * page flipping is strictly KEY_1 (prev) / KEY_2 (next), KEY_4 returns. */
    if (ui->nav.in_deck && key == TUTORIAL_KEY_ENTER) {
        if (ui->body_scroll && ui->scroll_max > 0) {
            ui->auto_scroll = !ui->auto_scroll;
            if (ui->auto_scroll) {
                int cur_y = (int)lv_obj_get_scroll_y(ui->body_scroll);
                if (cur_y < 0) cur_y = 0;
                if (cur_y > ui->scroll_max) cur_y = ui->scroll_max;
                ui->scroll_pos = (float)cur_y;
                if (cur_y >= ui->scroll_max)
                    ui->scroll_dir = -1;
                else if (cur_y <= 0)
                    ui->scroll_dir = 1;
                ui->scroll_pause_until = 0;
                ui->scroll_last_ms = lv_tick_get();
            }
            const guide_entry_t *deck = ui->nav.active_deck;
            const guide_page_t *pg = (deck && ui->nav.page_index >= 0 &&
                                      (size_t)ui->nav.page_index < deck->page_count)
                ? &deck->pages[ui->nav.page_index] : NULL;
            update_deck_hint(ui, pg);
        }
        return;
    }

    guide_input_t in = (guide_input_t)0;
    switch (key) {
    case TUTORIAL_KEY_PREV:  in = GUIDE_INPUT_PREV; break;
    case TUTORIAL_KEY_NEXT:  in = GUIDE_INPUT_NEXT; break;
    case TUTORIAL_KEY_ENTER: in = GUIDE_INPUT_ENTER; break;
    case TUTORIAL_KEY_BACK:  in = GUIDE_INPUT_BACK; break;
    default: return;
    }
    bool prev_in_deck = ui->nav.in_deck;
    int prev_depth = ui->nav.depth;
    int prev_page = ui->nav.page_index;
    const guide_entry_t *prev_deck = ui->nav.active_deck;
    if (guide_nav_apply(&ui->nav, in) && !ui->nav.should_exit) {
        bool do_fade = (ui->nav.in_deck != prev_in_deck) ||
                       (ui->nav.depth != prev_depth) ||
                       (ui->nav.in_deck &&
                        (ui->nav.page_index != prev_page || ui->nav.active_deck != prev_deck));
        refresh_screen(ui, do_fade);
    }
}

void tutorial_ui_tick(tutorial_ui_t *ui)
{
    if (ui->ve_started && !ui->ve_shown && ui->ve_value)
        ve_show_result(ui);
    if (ui->auto_scroll && ui->body_scroll && ui->scroll_max > 0) {
        uint32_t now = lv_tick_get();
        if (ui->scroll_pause_until && (int32_t)(now - ui->scroll_pause_until) < 0) {
            ui->scroll_last_ms = now;
            return;
        }
        ui->scroll_pause_until = 0;
        uint32_t dt = ui->scroll_last_ms ? (now - ui->scroll_last_ms) : 0;
        ui->scroll_last_ms = now;
        if (dt > 100u)
            dt = 100u;
        float speed = 24.0f * (float)ui->platform->height / 640.0f; /* logical px/sec */
        ui->scroll_pos += (float)ui->scroll_dir * speed * ((float)dt / 1000.0f);
        if (ui->scroll_pos >= (float)ui->scroll_max) {
            ui->scroll_pos = (float)ui->scroll_max;
            ui->scroll_dir = -1;
            ui->scroll_pause_until = now + 1200u;
        } else if (ui->scroll_pos <= 0.0f) {
            ui->scroll_pos = 0.0f;
            ui->scroll_dir = 1;
            ui->scroll_pause_until = now + 1200u;
        }
        lv_obj_scroll_to_y(ui->body_scroll, (int32_t)(ui->scroll_pos + 0.5f), LV_ANIM_OFF);
    }
}

bool tutorial_ui_should_exit(const tutorial_ui_t *ui)
{
    return ui->nav.should_exit;
}

bool tutorial_ui_should_mark_done(const tutorial_ui_t *ui)
{
    return ui->nav.mark_done;
}

void tutorial_ui_destroy(tutorial_ui_t *ui)
{
    if (!ui) return;
    for (int i = 0; i < 150 && ui->ve_started &&
         atomic_load(&ui->ve.status) == VE_CHECK_PENDING; i++) {
        nanosleep(&(struct timespec){ 0, 10000000 }, NULL);
    }
    if (ui->page) lv_obj_clean(ui->page);
    drop_cached_shot(ui);
    if (ui->font_title) lv_freetype_font_delete(ui->font_title);
    if (ui->font_body) lv_freetype_font_delete(ui->font_body);
    if (ui->font_small) lv_freetype_font_delete(ui->font_small);
    if (ui->font_micro) lv_freetype_font_delete(ui->font_micro);
    free(ui);
}
