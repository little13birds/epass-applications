#define _POSIX_C_SOURCE 200809L

#include "port/platform.h"
#include "ui/ui.h"

#include "hal_run.h"
#include <fcntl.h>
#include <lvgl.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* 与 rootfs S01app 约定: 首次开机教程完成后 touch 此文件, 之后跳过自动启动 */
#define QUICK_START_DONE "/etc/.quick_start_done"

static volatile sig_atomic_t stopping;

static void stop_signal(int signal_number)
{
    (void)signal_number;
    stopping = 1;
}

typedef struct {
    tutorial_platform_t platform;
    tutorial_ui_t *ui;
} tutorial_app_t;

static bool tick(void *userdata)
{
    tutorial_app_t *app = userdata;

    if (stopping || tutorial_ui_should_exit(app->ui))
        return false;
    tutorial_ui_handle_key(app->ui, tutorial_platform_read_key(&app->platform));
    tutorial_ui_tick(app->ui);
    uint32_t wait = lv_timer_handler();
    if (wait < 2U) wait = 2U;
    if (wait > 20U) wait = 20U;
    hal_idle(wait);
    return true;
}

static void mark_first_boot_done(void)
{
    int fd = open(QUICK_START_DONE, O_WRONLY | O_CREAT | O_CLOEXEC, 0644);
    if (fd >= 0) close(fd);
}

int main(int argc, char **argv)
{
    static tutorial_app_t app;
    const char *topic = NULL;
    const char *return_exe = NULL;
    const char *return_arg = NULL;
    bool force_first_boot = false;
    int result = 1;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--topic") == 0 && i + 1 < argc) {
            topic = argv[++i];
        } else if (strcmp(argv[i], "--return") == 0 && i + 1 < argc) {
            return_exe = argv[++i];
        } else if (strcmp(argv[i], "--return-arg") == 0 && i + 1 < argc) {
            return_arg = argv[++i];
        } else if (strcmp(argv[i], "--first-boot") == 0) {
            force_first_boot = true;
        }
    }

    /* Fix v1 bug: manual / --topic launch MUST NOT unlink QUICK_START_DONE.
     * First-boot onboarding only triggers when explicitly requested or when the
     * marker is absent and no --topic was supplied. */
    bool first_boot = !topic && (force_first_boot || access(QUICK_START_DONE, F_OK) != 0);
    tutorial_ui_opts_t opts = {
        .first_boot = first_boot,
        .topic = topic,
        .return_mode = (return_exe && return_exe[0] != '\0'),
    };

    signal(SIGINT, stop_signal);
    signal(SIGTERM, stop_signal);
    if (!tutorial_platform_init(&app.platform)) {
        fprintf(stderr, "failed to initialize DRM/LVGL/input\n");
        return 1;
    }
    app.ui = tutorial_ui_create_ex(&app.platform, &opts);
    if (!app.ui) {
        fprintf(stderr, "failed to create tutorial UI\n");
        goto cleanup;
    }

    hal_run(tick, &app);

    if (tutorial_ui_should_mark_done(app.ui) || (first_boot && !stopping))
        mark_first_boot_done();

    result = 0;
    tutorial_ui_destroy(app.ui);

cleanup:
    tutorial_platform_destroy(&app.platform);
    if (!stopping && return_exe && return_exe[0]) {
        if (return_arg && return_arg[0])
            execl(return_exe, return_exe, return_arg, (char *)NULL);
        else
            execl(return_exe, return_exe, (char *)NULL);
    }
    return result;
}
