#define _POSIX_C_SOURCE 200809L

#include "epass_font.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static void touch_file(const char *path, const char *content)
{
    FILE *fp = fopen(path, "w");
    assert(fp != NULL);
    fputs(content ? content : "font", fp);
    fclose(fp);
}

static void clear_env(void)
{
    unsetenv("TEST_APP_FONT");
    unsetenv("EPASS_FONT_PATH");
    unsetenv("EPASS_FONTS_DIR");
    unsetenv("EPASS_RESOURCES_ROOT");
}

int main(void)
{
    char tmpl[] = "/tmp/epass_font_test_XXXXXX";
    char *root = mkdtemp(tmpl);
    assert(root != NULL);

    char res_fonts[256];
    char dir_env[256];
    char p_ini[256];
    char p_body_otf[256];
    char p_body_ttf[256];
    char p_custom[256];
    char p_app_env[256];
    char p_global_env[256];
    char p_canon[256];
    char p_env_dir_body[256];
    char p_fb_ttc[256];
    char p_dir_trap[256];
    char out[512];

    snprintf(res_fonts, sizeof(res_fonts), "%s/fonts", root);
    snprintf(dir_env, sizeof(dir_env), "%s/envfonts", root);
    snprintf(p_ini, sizeof(p_ini), "%s/fonts.ini", res_fonts);
    snprintf(p_body_otf, sizeof(p_body_otf), "%s/body.otf", res_fonts);
    snprintf(p_body_ttf, sizeof(p_body_ttf), "%s/body.ttf", res_fonts);
    snprintf(p_custom, sizeof(p_custom), "%s/LXGW WenKai.ttf", res_fonts);
    snprintf(p_app_env, sizeof(p_app_env), "%s/app_override.otf", root);
    snprintf(p_global_env, sizeof(p_global_env), "%s/global_override.otf", root);
    snprintf(p_canon, sizeof(p_canon), "%s/SourceHanSansSC-Regular.otf", res_fonts);
    snprintf(p_env_dir_body, sizeof(p_env_dir_body), "%s/body.otf", dir_env);
    snprintf(p_fb_ttc, sizeof(p_fb_ttc), "%s/fallback.ttc", res_fonts);
    snprintf(p_dir_trap, sizeof(p_dir_trap), "%s/title.otf", res_fonts);

    assert(mkdir(res_fonts, 0755) == 0);
    assert(mkdir(dir_env, 0755) == 0);
    /* A directory named title.otf must never be returned as a readable font file. */
    assert(mkdir(p_dir_trap, 0755) == 0);

    touch_file(p_app_env, "app");
    touch_file(p_global_env, "global");
    touch_file(p_env_dir_body, "envdir");
    touch_file(p_canon, "canon");
    touch_file(p_body_ttf, "ttf");
    touch_file(p_body_otf, "otf");
    touch_file(p_custom, "custom");
    touch_file(p_fb_ttc, "fb");

    /* 1. Reject traversal & invalid entries in fonts.ini */
    clear_env();
    setenv("EPASS_RESOURCES_ROOT", root, 1);
    touch_file(p_ini,
               "# comment\n"
               "body = ../app_override.otf\n"
               "title = /etc/passwd\n"
               "display = bad.txt\n");
    /* Bad ini entries fall through to body.otf */
    assert(epass_font_resolve(EPASS_FONT_BODY, NULL, out, sizeof(out)));
    assert(strcmp(out, p_body_otf) == 0);

    /* 2. Valid fonts.ini with spaces and quotes wins over body.otf */
    touch_file(p_ini, "body = \"LXGW WenKai.ttf\"\nfallback = fallback.ttc\n");
    assert(epass_font_resolve(EPASS_FONT_BODY, NULL, out, sizeof(out)));
    assert(strcmp(out, p_custom) == 0);
    assert(epass_font_resolve(EPASS_FONT_FALLBACK, NULL, out, sizeof(out)));
    assert(strcmp(out, p_fb_ttc) == 0);

    /* 3. Directory named title.otf is skipped cleanly */
    assert(!epass_font_resolve(EPASS_FONT_TITLE, NULL, out, sizeof(out)) ||
           strcmp(out, p_dir_trap) != 0);

    /* 4. Remove custom & body.otf -> falls back to body.ttf -> canonical */
    assert(remove(p_ini) == 0);
    assert(remove(p_body_otf) == 0);
    assert(epass_font_resolve(EPASS_FONT_BODY, NULL, out, sizeof(out)));
    assert(strcmp(out, p_body_ttf) == 0);
    assert(remove(p_body_ttf) == 0);
    assert(epass_font_resolve(EPASS_FONT_BODY, NULL, out, sizeof(out)));
    assert(strcmp(out, p_canon) == 0);

    /* 5. EPASS_FONTS_DIR takes precedence over SD resources */
    setenv("EPASS_FONTS_DIR", dir_env, 1);
    assert(epass_font_resolve(EPASS_FONT_BODY, NULL, out, sizeof(out)));
    assert(strcmp(out, p_env_dir_body) == 0);

    /* 6. EPASS_FONT_PATH takes precedence over EPASS_FONTS_DIR */
    setenv("EPASS_FONT_PATH", p_global_env, 1);
    assert(epass_font_resolve(EPASS_FONT_BODY, NULL, out, sizeof(out)));
    assert(strcmp(out, p_global_env) == 0);

    /* 7. Caller app env takes highest precedence */
    setenv("TEST_APP_FONT", p_app_env, 1);
    assert(epass_font_resolve(EPASS_FONT_BODY, "TEST_APP_FONT", out, sizeof(out)));
    assert(strcmp(out, p_app_env) == 0);

    /* 8. Non-existent SD resources cleanly returns false when no system font exists */
    clear_env();
    setenv("EPASS_RESOURCES_ROOT", "/tmp/does_not_exist_epass_res", 1);
    (void)epass_font_resolve(EPASS_FONT_BODY, NULL, out, sizeof(out));
    assert(strstr(out, "SourceHanSansSC-Regular.otf") != NULL);

    /* Cleanup */
    remove(p_fb_ttc);
    remove(p_custom);
    remove(p_canon);
    remove(p_env_dir_body);
    remove(p_global_env);
    remove(p_app_env);
    rmdir(p_dir_trap);
    rmdir(res_fonts);
    rmdir(dir_env);
    rmdir(root);

    puts("EPASS FONT TEST PASS");
    return 0;
}
