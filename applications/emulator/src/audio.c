#include "audio.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "audio_core.h"

#ifndef EMU_AUDIO_WITH_ALSA

emu_audio_t *emu_audio_open(unsigned source_rate)
{
    (void)source_rate;
    return NULL;
}
void emu_audio_close(emu_audio_t *audio) { (void)audio; }
void emu_audio_set_source_rate(emu_audio_t *audio, unsigned source_rate)
{
    (void)audio;
    (void)source_rate;
}
void emu_audio_set_paused(emu_audio_t *audio, bool paused)
{
    (void)audio;
    (void)paused;
}
void emu_audio_set_volume(emu_audio_t *audio, unsigned percent)
{
    (void)audio;
    (void)percent;
}
unsigned emu_audio_get_volume(const emu_audio_t *audio)
{
    (void)audio;
    return EMU_AUDIO_DEFAULT_VOLUME;
}
const char *emu_audio_status(const emu_audio_t *audio)
{
    (void)audio;
    return "OFF";
}
const char *emu_audio_last_error(void)
{
    return "NO ALSA";
}

uint32_t emu_audio_frame_period(emu_audio_t *audio, uint32_t nominal_us)
{
    (void)audio;
    return nominal_us;
}

void emu_audio_push(emu_audio_t *audio, const int16_t *stereo, size_t frames)
{
    (void)audio;
    (void)stereo;
    (void)frames;
}

#else

#include <pthread.h>
#include <stdatomic.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <sound/asound.h>
#include <tinyalsa/asoundlib.h>

#include "epass_audio_device.h"
#include "epass_audio_focus.h"

static const char *g_audio_last_error = "IDLE";

const char *emu_audio_last_error(void)
{
    return g_audio_last_error ? g_audio_last_error : "IDLE";
}

struct emu_audio {
    emu_audio_core_t core;
    pthread_mutex_t mutex;
    pthread_cond_t cond;
    struct pcm *pcm;
    int focus_fd;
    pthread_t worker;
    bool worker_started;
    bool stop;
    bool paused;
    atomic_int failure;
    unsigned card;
    unsigned volume_pct;
    unsigned last_underruns;
    uint64_t written_blocks;
    char status[32]; /* immutable after starting the worker */
};

static int find_card(void)
{
    return epass_codec_card();
}

static struct pcm *open_pcm(unsigned card)
{
    /* Keep game controls responsive: avoid queuing 340 ms of stale audio. */
    const unsigned counts[] = {8, 16, 32};
    for (unsigned i = 0; i < sizeof(counts) / sizeof(counts[0]); ++i) {
        unsigned count = counts[i];
        unsigned start = 4 < count ? 4 : count / 2;
        struct pcm_config config = {
            .channels = EMU_AUDIO_CHANNELS,
            .rate = EMU_AUDIO_RATE,
            .period_size = EMU_AUDIO_PERIOD_FRAMES,
            .period_count = count,
            .format = PCM_FORMAT_S16_LE,
            .start_threshold = EMU_AUDIO_PERIOD_FRAMES * start,
            .stop_threshold = EMU_AUDIO_PERIOD_FRAMES * count,
        };
        struct pcm *pcm = pcm_open(card, 0, PCM_OUT, &config);
        if (pcm && pcm_is_ready(pcm))
            return pcm;
        if (pcm)
            pcm_close(pcm);
    }
    return NULL;
}

static int write_block(emu_audio_t *audio, const int16_t *samples)
{
    int fd = pcm_get_file_descriptor(audio->pcm);
    unsigned offset = 0;
    while (offset < EMU_AUDIO_PERIOD_FRAMES) {
        struct snd_xferi transfer = {
            .buf = (void *)(samples + offset * EMU_AUDIO_CHANNELS),
            .frames = EMU_AUDIO_PERIOD_FRAMES - offset,
        };
        if (ioctl(fd, SNDRV_PCM_IOCTL_WRITEI_FRAMES, &transfer) < 0) {
            if (errno == EINTR)
                continue;
            return -errno;
        }
        if (transfer.result <= 0 ||
            (unsigned long)transfer.result >
                (unsigned long)(EMU_AUDIO_PERIOD_FRAMES - offset))
            return -EIO;
        offset += (unsigned)transfer.result;
    }
    return 0;
}

/* Direct WRITEI bypasses TinyALSA's state tracking. After an XRUN the
 * cached "prepared" bit can still be set, so use the kernel operation. */
static int prepare_pcm(struct pcm *pcm)
{
    int rc;
    do {
        rc = ioctl(pcm_get_file_descriptor(pcm), SNDRV_PCM_IOCTL_PREPARE);
    } while (rc < 0 && errno == EINTR);
    return rc < 0 ? -errno : 0;
}

static int write_with_recovery(emu_audio_t *audio, const int16_t *samples)
{
    for (unsigned tries = 0; ; ++tries) {
        int error = write_block(audio, samples);
        if (!error)
            return 0;
        if (tries == 3 || (error != -EPIPE && error != -EBADFD && error != -ESTRPIPE))
            return error;
        error = prepare_pcm(audio->pcm);
        if (error)
            return error;
    }
}

static void *audio_worker(void *arg)
{
    emu_audio_t *audio = arg;
    int16_t block[EMU_AUDIO_PERIOD_FRAMES * EMU_AUDIO_CHANNELS];
    bool prepared = false;
    unsigned attempts = 0;

    for (;;) {
        pthread_mutex_lock(&audio->mutex);
        while (!audio->stop && atomic_load(&audio->failure))
            pthread_cond_wait(&audio->cond, &audio->mutex);
        if (audio->stop) {
            pthread_mutex_unlock(&audio->mutex);
            break;
        }
        pthread_mutex_unlock(&audio->mutex);

        if (!audio->pcm)
            audio->pcm = open_pcm(audio->card);
        int error = audio->pcm ? 0 : -ENODEV;
        if (!error && !prepared) {
            error = prepare_pcm(audio->pcm);
            prepared = !error;
        }
        if (error)
            goto recover;

        /* Keep the clock running even while the game queue refills. */
        pthread_mutex_lock(&audio->mutex);
        if (audio->paused)
            memset(block, 0, sizeof(block));
        else
            emu_audio_core_render(&audio->core, block, audio->volume_pct);
        pthread_mutex_unlock(&audio->mutex);
        error = write_with_recovery(audio, block);
        if (!error) {
            attempts = 0;
            audio->written_blocks++;
            continue;
        }

recover:
        fprintf(stderr, "emulator: PCM %s: %s (%d)\n",
                prepared ? "write" : "prepare/open", strerror(-error), -error);
        if (audio->pcm) {
            pcm_close(audio->pcm);
            audio->pcm = NULL;
        }
        prepared = false;
        pthread_mutex_lock(&audio->mutex);
        audio->core.primed = false;
        audio->core.gain_q15 = 0;
        pthread_mutex_unlock(&audio->mutex);
        if (++attempts >= 3) {
            pthread_mutex_lock(&audio->mutex);
            atomic_store(&audio->failure, -error);
            pthread_mutex_unlock(&audio->mutex);
            attempts = 0;
        } else {
            usleep(20000 * attempts);
        }
    }
    return NULL;
}

emu_audio_t *emu_audio_open(unsigned source_rate)
{
    emu_audio_t *audio = calloc(1, sizeof(*audio));
    if (!audio)
        return NULL;
    audio->focus_fd = -1;
    atomic_init(&audio->failure, 0);
    if (pthread_mutex_init(&audio->mutex, NULL) != 0)
        goto fail;
    if (pthread_cond_init(&audio->cond, NULL) != 0)
        goto fail_mutex;

    int card = find_card();
    if (card < 0) {
        g_audio_last_error = "NO CARD";
        goto fail_cond;
    }
    audio->focus_fd = epass_audio_acquire();
    if (audio->focus_fd < 0) {
        g_audio_last_error = "BUSY";
        fprintf(stderr, "emulator: audio busy (another app holds focus)\n");
        goto fail_cond;
    }
    audio->card = (unsigned)card;
    audio->pcm = open_pcm(audio->card);
    if (!audio->pcm) {
        g_audio_last_error = "PCM FAIL";
        fprintf(stderr, "emulator: cannot open Passport-TAC5242 PCM at 48000\n");
        goto fail_focus;
    }
    emu_audio_core_reset(&audio->core, source_rate);
    audio->volume_pct = EMU_AUDIO_DEFAULT_VOLUME;
    audio->paused = true;
    snprintf(audio->status, sizeof(audio->status), "OK C%d", card);
    g_audio_last_error = "OK";
    fprintf(stderr, "emulator: audio opened card=%d rate=%u vol=%u%%\n",
            card, source_rate, audio->volume_pct);
    if (pthread_create(&audio->worker, NULL, audio_worker, audio) != 0) {
        g_audio_last_error = "THREAD FAIL";
        goto fail_pcm;
    }
    audio->worker_started = true;
    return audio;

fail_pcm:
    pcm_close(audio->pcm);
    audio->pcm = NULL;
fail_focus:
    epass_audio_release(&audio->focus_fd);
fail_cond:
    pthread_cond_destroy(&audio->cond);
fail_mutex:
    pthread_mutex_destroy(&audio->mutex);
fail:
    free(audio);
    return NULL;
}

void emu_audio_close(emu_audio_t *audio)
{
    if (!audio)
        return;
    pthread_mutex_lock(&audio->mutex);
    audio->stop = true;
    pthread_cond_broadcast(&audio->cond);
    pthread_mutex_unlock(&audio->mutex);
    if (audio->worker_started)
        pthread_join(audio->worker, NULL);
    if (audio->pcm)
        pcm_close(audio->pcm);
    epass_audio_release(&audio->focus_fd);
    pthread_cond_destroy(&audio->cond);
    pthread_mutex_destroy(&audio->mutex);
    free(audio);
}

void emu_audio_set_source_rate(emu_audio_t *audio, unsigned source_rate)
{
    if (!audio)
        return;
    pthread_mutex_lock(&audio->mutex);
    emu_audio_core_reset(&audio->core, source_rate);
    audio->last_underruns = 0;
    pthread_mutex_unlock(&audio->mutex);
}

void emu_audio_set_paused(emu_audio_t *audio, bool paused)
{
    if (!audio)
        return;
    pthread_mutex_lock(&audio->mutex);
    if (paused) {
        if (!audio->paused)
            audio->last_underruns += audio->core.underruns;
        audio->paused = true;
        emu_audio_core_reset(&audio->core, audio->core.resampler.source_rate);
    } else {
        audio->paused = false;
        /* A new ROM or resume can retry a previously unavailable endpoint. */
        atomic_store(&audio->failure, 0);
    }
    pthread_cond_broadcast(&audio->cond);
    pthread_mutex_unlock(&audio->mutex);
}

void emu_audio_set_volume(emu_audio_t *audio, unsigned percent)
{
    if (!audio)
        return;
    if (percent > 100u)
        percent = 100u;
    pthread_mutex_lock(&audio->mutex);
    audio->volume_pct = percent;
    pthread_mutex_unlock(&audio->mutex);
}

unsigned emu_audio_get_volume(const emu_audio_t *audio)
{
    if (!audio)
        return EMU_AUDIO_DEFAULT_VOLUME;
    return audio->volume_pct;
}

const char *emu_audio_status(const emu_audio_t *audio)
{
    if (!audio)
        return g_audio_last_error ? g_audio_last_error : "IDLE";
    int error = atomic_load(&audio->failure);
    if (!error && !audio->last_underruns)
        return audio->status;
    static _Thread_local char message[32];
    if (error)
        snprintf(message, sizeof(message), "PCM ERR %d", error);
    else
        snprintf(message, sizeof(message), "OK C%u U%u", audio->card,
                 audio->last_underruns);
    return message;
}

uint32_t emu_audio_frame_period(emu_audio_t *audio, uint32_t nominal_us)
{
    if (!audio || atomic_load(&audio->failure))
        return nominal_us;
    pthread_mutex_lock(&audio->mutex);
    uint32_t period = emu_audio_core_frame_period(&audio->core, nominal_us);
    pthread_mutex_unlock(&audio->mutex);
    return period;
}

void emu_audio_push(emu_audio_t *audio, const int16_t *stereo, size_t frames)
{
    if (!audio || !stereo || !frames)
        return;
    pthread_mutex_lock(&audio->mutex);
    if (!audio->paused && !atomic_load(&audio->failure)) {
        emu_audio_core_push(&audio->core, stereo, frames);
    }
    pthread_mutex_unlock(&audio->mutex);
}

#endif
