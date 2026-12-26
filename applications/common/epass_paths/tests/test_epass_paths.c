#define _POSIX_C_SOURCE 200809L
#include "epass_paths.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int main(void)
{
    char tmpl[] = "/tmp/epass-paths-test-XXXXXX";
    char *root = mkdtemp(tmpl);
    assert(root != NULL);

    char cfg_root[256], res_root[256], out[512], expected[512];
    int n = snprintf(cfg_root, sizeof(cfg_root), "%s/cfg/", root);
    assert(n > 0 && (size_t)n < sizeof(cfg_root));
    n = snprintf(res_root, sizeof(res_root), "%s/res", root);
    assert(n > 0 && (size_t)n < sizeof(res_root));

    unsetenv("EPASS_CONFIG_ROOT");
    unsetenv("EPASS_RESOURCES_ROOT");
    assert(strcmp(epass_config_root(), "/sd/config") == 0);
    assert(strcmp(epass_resources_root(), "/sd/resources") == 0);
    assert(epass_config_dir("sonix_music", out, sizeof(out), false));
    assert(strcmp(out, "/sd/config/sonix_music") == 0);
    assert(epass_resources_path("dicts/zh.dict", out, sizeof(out)));
    assert(strcmp(out, "/sd/resources/dicts/zh.dict") == 0);

    assert(setenv("EPASS_CONFIG_ROOT", cfg_root, 1) == 0);
    assert(setenv("EPASS_RESOURCES_ROOT", res_root, 1) == 0);

    assert(epass_config_dir("ebook_reader", out, sizeof(out), true));
    n = snprintf(expected, sizeof(expected), "%s/cfg/ebook_reader", root);
    assert(n > 0 && (size_t)n < sizeof(expected));
    assert(strcmp(out, expected) == 0);
    assert(epass_is_dir(out));

    assert(epass_config_path("emulator", "saves/gb/test.sav", out, sizeof(out), true));
    n = snprintf(expected, sizeof(expected), "%s/cfg/emulator/saves/gb/test.sav", root);
    assert(n > 0 && (size_t)n < sizeof(expected));
    assert(strcmp(out, expected) == 0);
    n = snprintf(expected, sizeof(expected), "%s/cfg/emulator/saves/gb", root);
    assert(n > 0 && (size_t)n < sizeof(expected));
    assert(epass_is_dir(expected));

    assert(epass_resources_path("fonts/SourceHanSansSC-Regular.otf", out, sizeof(out)));
    n = snprintf(expected, sizeof(expected), "%s/res/fonts/SourceHanSansSC-Regular.otf", root);
    assert(n > 0 && (size_t)n < sizeof(expected));
    assert(strcmp(out, expected) == 0);

    /* Reject unsafe segments */
    assert(!epass_config_dir("../evil", out, sizeof(out), false));
    assert(!epass_config_dir("a/b", out, sizeof(out), false));
    assert(!epass_config_dir("", out, sizeof(out), false));
    assert(!epass_config_path("app", "/abs", out, sizeof(out), false));
    assert(!epass_config_path("app", "a/../b", out, sizeof(out), false));
    assert(!epass_config_path("app", "a//b", out, sizeof(out), false));
    assert(!epass_resources_path("../secret", out, sizeof(out)));

    /* Cleanup */
    snprintf(expected, sizeof(expected), "%s/cfg/emulator/saves/gb", root);
    assert(rmdir(expected) == 0);
    snprintf(expected, sizeof(expected), "%s/cfg/emulator/saves", root);
    assert(rmdir(expected) == 0);
    snprintf(expected, sizeof(expected), "%s/cfg/emulator", root);
    assert(rmdir(expected) == 0);
    snprintf(expected, sizeof(expected), "%s/cfg/ebook_reader", root);
    assert(rmdir(expected) == 0);
    snprintf(expected, sizeof(expected), "%s/cfg", root);
    assert(rmdir(expected) == 0);
    assert(rmdir(root) == 0);

    puts("EPASS PATHS TEST PASS");
    return 0;
}
