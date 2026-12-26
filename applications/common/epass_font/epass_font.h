#ifndef EPASS_FONT_H
#define EPASS_FONT_H

/*
 * Unified dual-path font resolver for ArkEPass-Rev.
 *
 * Resolution order (deterministic, zero private app font paths):
 *   1. Explicit diagnostic env var passed by caller (e.g. "SONIX_FONT_PATH",
 *      "EBOOK_FONT_PATH"), if readable regular file.
 *   2. Global diagnostic env var "EPASS_FONT_PATH" (for EPASS_FONT_BODY).
 *   3. "EPASS_FONTS_DIR" env override (WASM / host tests).
 *   4. SD public resource directory (<EPASS_RESOURCES_ROOT or /sd/resources>/fonts/):
 *        a. fonts.ini mapping: <role>=<safe_filename>
 *        b. <role>.otf, <role>.ttf (and <role>.ttc for FALLBACK)
 *        c. <canonical_name>.otf, <canonical_name>.ttf (and NotoSansCJK-Regular.ttc for FALLBACK)
 *   5. Compile-time system default path macro (FONT_BODY_PATH / FONT_TITLE_PATH /
 *      FONT_DISPLAY_PATH / FONT_ICON_PATH from epass-fonts.pc).
 *   6. FONT_REGISTRY_DIR/<canonical_name> (if defined).
 *   7. /usr/share/fonts/epass/<canonical_name>
 *      (and /usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc for FALLBACK).
 */

#include <ctype.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef EPASS_SD_RESOURCES_DIR
#define EPASS_SD_RESOURCES_DIR "/sd/resources"
#endif

#ifndef EPASS_SD_FONTS_DIR
#define EPASS_SD_FONTS_DIR EPASS_SD_RESOURCES_DIR "/fonts"
#endif

#ifndef EPASS_SYS_FONTS_DIR
#define EPASS_SYS_FONTS_DIR "/usr/share/fonts/epass"
#endif

typedef enum epass_font_role {
    EPASS_FONT_BODY = 0,
    EPASS_FONT_TITLE,
    EPASS_FONT_DISPLAY,
    EPASS_FONT_ICON,
    EPASS_FONT_FALLBACK,
    EPASS_FONT_ROLE_COUNT
} epass_font_role_t;

static inline const char *epass_font_role_key(epass_font_role_t role)
{
    switch (role) {
    case EPASS_FONT_BODY:     return "body";
    case EPASS_FONT_TITLE:    return "title";
    case EPASS_FONT_DISPLAY:  return "display";
    case EPASS_FONT_ICON:     return "icon";
    case EPASS_FONT_FALLBACK: return "fallback";
    default:                  return NULL;
    }
}

static inline const char *epass_font_canonical_otf(epass_font_role_t role)
{
    switch (role) {
    case EPASS_FONT_BODY:     return "SourceHanSansSC-Regular.otf";
    case EPASS_FONT_TITLE:    return "SourceHanSerifSC-Heavy.otf";
    case EPASS_FONT_DISPLAY:  return "BebasNeue.otf";
    case EPASS_FONT_ICON:     return "Font-Awesome-7-Free-Solid-900.otf";
    case EPASS_FONT_FALLBACK: return "NotoSansCJK-Regular.ttc";
    default:                  return NULL;
    }
}

static inline const char *epass_font_canonical_ttf(epass_font_role_t role)
{
    switch (role) {
    case EPASS_FONT_BODY:     return "SourceHanSansSC-Regular.ttf";
    case EPASS_FONT_TITLE:    return "SourceHanSerifSC-Heavy.ttf";
    case EPASS_FONT_DISPLAY:  return "BebasNeue.ttf";
    case EPASS_FONT_ICON:     return "Font-Awesome-7-Free-Solid-900.ttf";
    case EPASS_FONT_FALLBACK: return "fallback.ttf";
    default:                  return NULL;
    }
}

static inline const char *epass_font_macro_path(epass_font_role_t role)
{
    const char *p = NULL;
    switch (role) {
    case EPASS_FONT_BODY:
#ifdef FONT_BODY_PATH
        p = FONT_BODY_PATH;
#endif
        break;
    case EPASS_FONT_TITLE:
#ifdef FONT_TITLE_PATH
        p = FONT_TITLE_PATH;
#endif
        break;
    case EPASS_FONT_DISPLAY:
#ifdef FONT_DISPLAY_PATH
        p = FONT_DISPLAY_PATH;
#endif
        break;
    case EPASS_FONT_ICON:
#ifdef FONT_ICON_PATH
        p = FONT_ICON_PATH;
#endif
        break;
    default:
        break;
    }
    return p;
}

static inline bool epass_font_readable_file(const char *path)
{
    struct stat st;
    if (!path || !path[0])
        return false;
    if (stat(path, &st) != 0)
        return false;
    return S_ISREG(st.st_mode) && access(path, R_OK) == 0;
}

static inline bool epass_font_set_path(char *out, size_t cap, const char *path)
{
    int n;
    if (!out || cap == 0 || !path || !path[0])
        return false;
    n = snprintf(out, cap, "%s", path);
    return n > 0 && (size_t)n < cap;
}

static inline bool epass_font_join(char *out, size_t cap, const char *dir, const char *file)
{
    int n;
    if (!out || cap == 0 || !dir || !dir[0] || !file || !file[0])
        return false;
    n = snprintf(out, cap, "%s/%s", dir, file);
    return n > 0 && (size_t)n < cap;
}

static inline bool epass_font_ci_eq(const char *a, const char *b)
{
    if (!a || !b)
        return false;
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
            return false;
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

static inline bool epass_font_has_ext(const char *name)
{
    const char *dot = strrchr(name, '.');
    if (!dot)
        return false;
    return epass_font_ci_eq(dot, ".otf") ||
           epass_font_ci_eq(dot, ".ttf") ||
           epass_font_ci_eq(dot, ".ttc");
}

static inline bool epass_font_is_safe_name(const char *name)
{
    size_t len;
    if (!name || !name[0])
        return false;
    len = strlen(name);
    if (len >= 200)
        return false;
    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0)
        return false;
    for (size_t i = 0; i < len; ++i) {
        unsigned char c = (unsigned char)name[i];
        if (c < 0x20 || c == '/' || c == '\\' || c == ':')
            return false;
    }
    return epass_font_has_ext(name);
}

static inline void epass_font_trim(char *s)
{
    char *start = s;
    size_t len;
    while (*start && isspace((unsigned char)*start))
        ++start;
    if (start != s)
        memmove(s, start, strlen(start) + 1);
    len = strlen(s);
    while (len > 0 && isspace((unsigned char)s[len - 1]))
        s[--len] = '\0';
}

static inline bool epass_font_read_ini(const char *fonts_dir, const char *role_key,
                                       char *out, size_t out_cap)
{
    char ini_path[512];
    char line[320];
    FILE *fp;
    bool found = false;

    if (!epass_font_join(ini_path, sizeof(ini_path), fonts_dir, "fonts.ini"))
        return false;
    if (!epass_font_readable_file(ini_path))
        return false;
    fp = fopen(ini_path, "r");
    if (!fp)
        return false;

    while (fgets(line, (int)sizeof(line), fp)) {
        char *eq;
        char *key;
        char *val;
        size_t vlen;
        epass_font_trim(line);
        if (!line[0] || line[0] == '#' || line[0] == ';')
            continue;
        eq = strchr(line, '=');
        if (!eq)
            continue;
        *eq = '\0';
        key = line;
        val = eq + 1;
        epass_font_trim(key);
        epass_font_trim(val);
        vlen = strlen(val);
        if (vlen >= 2 && val[0] == '"' && val[vlen - 1] == '"') {
            val[vlen - 1] = '\0';
            ++val;
            epass_font_trim(val);
        }
        if (!epass_font_ci_eq(key, role_key))
            continue;
        if (epass_font_is_safe_name(val)) {
            char cand[512];
            if (epass_font_join(cand, sizeof(cand), fonts_dir, val) &&
                epass_font_readable_file(cand)) {
                found = epass_font_set_path(out, out_cap, cand);
                if (found)
                    break;
            }
        }
    }
    fclose(fp);
    return found;
}

static inline bool epass_font_try_dir(const char *dir, epass_font_role_t role,
                                      bool read_ini, char *out, size_t out_cap)
{
    const char *key = epass_font_role_key(role);
    const char *canon_otf = epass_font_canonical_otf(role);
    const char *canon_ttf = epass_font_canonical_ttf(role);
    char alias[64];
    char cand[512];

    if (!dir || !dir[0] || !key)
        return false;

    if (read_ini && epass_font_read_ini(dir, key, out, out_cap))
        return true;

    snprintf(alias, sizeof(alias), "%s.otf", key);
    if (epass_font_join(cand, sizeof(cand), dir, alias) && epass_font_readable_file(cand))
        return epass_font_set_path(out, out_cap, cand);

    snprintf(alias, sizeof(alias), "%s.ttf", key);
    if (epass_font_join(cand, sizeof(cand), dir, alias) && epass_font_readable_file(cand))
        return epass_font_set_path(out, out_cap, cand);

    if (role == EPASS_FONT_FALLBACK) {
        snprintf(alias, sizeof(alias), "%s.ttc", key);
        if (epass_font_join(cand, sizeof(cand), dir, alias) && epass_font_readable_file(cand))
            return epass_font_set_path(out, out_cap, cand);
    }

    if (canon_otf && epass_font_join(cand, sizeof(cand), dir, canon_otf) &&
        epass_font_readable_file(cand))
        return epass_font_set_path(out, out_cap, cand);

    if (canon_ttf && epass_font_join(cand, sizeof(cand), dir, canon_ttf) &&
        epass_font_readable_file(cand))
        return epass_font_set_path(out, out_cap, cand);

    return false;
}

static inline bool epass_font_resolve(epass_font_role_t role, const char *app_env,
                                      char *out, size_t out_cap)
{
    const char *env;
    const char *res_root;
    const char *macro_path;
    const char *canon_otf;
    char sd_fonts_dir[512];
    char cand[512];

    if (!out || out_cap == 0)
        return false;
    out[0] = '\0';
    if ((int)role < 0 || role >= EPASS_FONT_ROLE_COUNT)
        return false;

    /* 1. App-specific diagnostic env var (e.g. SONIX_FONT_PATH / EBOOK_FONT_PATH). */
    if (app_env && app_env[0]) {
        env = getenv(app_env);
        if (env && env[0] && epass_font_readable_file(env))
            return epass_font_set_path(out, out_cap, env);
    }

    /* 2. Global diagnostic env var (for body UI font). */
    if (role == EPASS_FONT_BODY) {
        env = getenv("EPASS_FONT_PATH");
        if (env && env[0] && epass_font_readable_file(env))
            return epass_font_set_path(out, out_cap, env);
    }

    /* 3. Directory override env var (WASM / host tests). */
    env = getenv("EPASS_FONTS_DIR");
    if (env && env[0] && epass_font_try_dir(env, role, true, out, out_cap))
        return true;

    /* 4. Public SD resource directory: <EPASS_RESOURCES_ROOT or /sd/resources>/fonts/. */
    res_root = getenv("EPASS_RESOURCES_ROOT");
    if (!res_root || !res_root[0])
        res_root = EPASS_SD_RESOURCES_DIR;
    if (epass_font_join(sd_fonts_dir, sizeof(sd_fonts_dir), res_root, "fonts") &&
        epass_font_try_dir(sd_fonts_dir, role, true, out, out_cap))
        return true;

    /* 5. Compile-time system default path from epass-fonts.pc. */
    macro_path = epass_font_macro_path(role);
    if (macro_path && macro_path[0] && epass_font_readable_file(macro_path))
        return epass_font_set_path(out, out_cap, macro_path);

    /* 6. FONT_REGISTRY_DIR canonical filename (if configured). */
    canon_otf = epass_font_canonical_otf(role);
#ifdef FONT_REGISTRY_DIR
    if (canon_otf) {
        const char *reg_dir = FONT_REGISTRY_DIR;
        if (reg_dir && reg_dir[0] &&
            epass_font_join(cand, sizeof(cand), reg_dir, canon_otf) &&
            epass_font_readable_file(cand))
            return epass_font_set_path(out, out_cap, cand);
    }
#endif

    /* 7. Hard system default directory fallback (/usr/share/fonts/epass/). */
    if (canon_otf && epass_font_join(cand, sizeof(cand), EPASS_SYS_FONTS_DIR, canon_otf) &&
        epass_font_readable_file(cand))
        return epass_font_set_path(out, out_cap, cand);

    if (role == EPASS_FONT_FALLBACK) {
        const char *noto = "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc";
        if (epass_font_readable_file(noto))
            return epass_font_set_path(out, out_cap, noto);
        return false;
    }

    /* No readable file found: still populate canonical default for error logs. */
    if (macro_path && macro_path[0])
        (void)epass_font_set_path(out, out_cap, macro_path);
    else if (canon_otf)
        (void)epass_font_join(out, out_cap, EPASS_SYS_FONTS_DIR, canon_otf);
    return false;
}

#ifdef __cplusplus
}
#endif

#endif /* EPASS_FONT_H */
