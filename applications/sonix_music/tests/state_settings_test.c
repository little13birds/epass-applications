#define _POSIX_C_SOURCE 200809L
#include "library_db.h"
#include "state.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int main(void)
{
    char directory[] = "/tmp/sonix-settings-XXXXXX";
    assert(mkdtemp(directory));
    sonix_state_t saved, loaded;
    sonix_state_init(&saved, directory);
    saved.volume = 23;
    saved.play_mode = PLAY_MODE_SHUFFLE_REPEAT;
    saved.force_16bit = true;
    snprintf(saved.last_browser_dir, sizeof(saved.last_browser_dir), "/sd/music/OST");
    assert(sonix_state_save_cfg(&saved));
    sonix_state_toggle_fav(&saved, "/sd/music/a.flac");
    assert(sonix_state_save_favs(&saved));
    sonix_state_inc_playcount(&saved, "/sd/music/a.flac");
    sonix_state_inc_playcount(&saved, "/sd/music/a.flac");
    assert(sonix_state_save_counts(&saved));
    char *q[] = {"/sd/music/a.flac", "/sd/music/b.mp3"};
    assert(sonix_state_save_queue(&saved, q, 2));

    sonix_state_init(&loaded, directory);
    sonix_state_load(&loaded);
    assert(loaded.volume == 23);
    assert(loaded.play_mode == PLAY_MODE_SHUFFLE_REPEAT);
    assert(loaded.force_16bit);
    assert(!strcmp(loaded.last_browser_dir, "/sd/music/OST"));
    assert(sonix_state_is_fav(&loaded, "/sd/music/a.flac"));
    assert(sonix_state_get_playcount(&loaded, "/sd/music/a.flac") == 2);
    char **lq = NULL;
    size_t lqn = sonix_state_load_queue(&loaded, &lq);
    assert(lqn == 2 && !strcmp(lq[0], "/sd/music/a.flac") && !strcmp(lq[1], "/sd/music/b.mp3"));
    sonix_state_free_queue(lq, lqn);

    sonix_state_free(&saved);
    sonix_state_free(&loaded);
    char path[320];
    snprintf(path, sizeof(path), "%s/sonix_music.sqlite", directory);
    music_db_purge(path);
    rmdir(directory);
    puts("state_settings_test passed");
    return 0;
}
