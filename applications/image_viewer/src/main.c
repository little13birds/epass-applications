#include "port/platform.h"
#include "ui/ui.h"
#include "viewer/gallery.h"
#include "../../common/epass_guide/epass_guide.h"

#include "hal_run.h"
#include <limits.h>
#include <lvgl.h>
#include <signal.h>
#include <stdio.h>
#include <unistd.h>

static volatile sig_atomic_t stopping;

static void stop_signal(int signal_number)
{
    (void)signal_number;
    stopping = 1;
}

typedef struct {
    iv_gallery_t gallery;
    iv_platform_t platform;
    iv_ui_t *ui;
} iv_app_t;

static bool tick(void *userdata)
{
    iv_app_t *app = userdata;
    if(stopping || iv_ui_should_exit(app->ui)) return false;

    hal_input_event_t ev;
    while(iv_platform_next_event(&app->platform, &ev))
        iv_ui_handle_event(app->ui, &ev);
    iv_ui_tick(app->ui, lv_tick_get());

    uint32_t wait = lv_timer_handler();
    if(wait < 2) wait = 2;
    if(wait > 16) wait = 16;
    hal_idle(wait);
    return true;
}

int main(int argc, char **argv)
{
    static iv_app_t app;
    int result = 1;
    bool open_help = false;
    bool start_in_browser = false;
    const char *root_dir = "/sd/pictures";

    signal(SIGINT, stop_signal);
    signal(SIGTERM, stop_signal);

    if(argc >= 2) {
        if(!iv_gallery_load(&app.gallery, argv[1])) {
            fprintf(stderr, "failed to enumerate images beside: %s\n", argv[1]);
            return 1;
        }
    } else {
        start_in_browser = true;
        if(access(root_dir, R_OK | X_OK) != 0)
            root_dir = "/sd";
        (void)iv_gallery_open_dir(&app.gallery, root_dir);
    }

    if(!iv_platform_init(&app.platform)) {
        fprintf(stderr, "failed to initialize DRM/LVGL/input\n");
        iv_gallery_free(&app.gallery);
        return 1;
    }
    app.ui = iv_ui_create(&app.platform, &app.gallery, start_in_browser, root_dir);
    if(!app.ui) goto cleanup;

    hal_run(tick, &app);

    open_help = !stopping && iv_ui_help_requested(app.ui);
    char self_exe[PATH_MAX] = {0};
    if (open_help) {
        ssize_t n = readlink("/proc/self/exe", self_exe, sizeof(self_exe) - 1);
        if (n <= 0) snprintf(self_exe, sizeof(self_exe), "%s", argv[0]);
    }
    result = 0;
    iv_ui_destroy(app.ui);
cleanup:
    iv_platform_destroy(&app.platform);
    iv_gallery_free(&app.gallery);
    if (result == 0 && open_help)
        (void)epass_guide_exec("image_viewer", self_exe, argc >= 2 ? argv[1] : NULL);
    return result;
}
