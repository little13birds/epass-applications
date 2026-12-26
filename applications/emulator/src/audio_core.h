#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The emulator process always produces this one hardware-native stream. */
#define EMU_AUDIO_RATE 48000u
#define EMU_AUDIO_CHANNELS 2u
#define EMU_AUDIO_PERIOD_FRAMES 512u
#define EMU_AUDIO_PREROLL_FRAMES (6u * EMU_AUDIO_PERIOD_FRAMES)
#define EMU_AUDIO_RING_FRAMES 16384u
#define EMU_AUDIO_RING_MASK (EMU_AUDIO_RING_FRAMES - 1u)
#define EMU_AUDIO_DEFAULT_VOLUME 60u

typedef struct {
    unsigned source_rate;
    bool bypass;
    bool have_prev;
    int16_t prev_l;
    int16_t prev_r;
    /* Q20 fraction between prev and the incoming frame; one integer is 1<<20. */
    uint32_t step_q20;
    uint32_t phase_q20;
} emu_audio_resampler_t;

/*
 * Pure, single-threaded part of the audio path. The device layer owns the
 * locking and supplies/consumes these functions. Keeping this file free of
 * TinyALSA/pthread allows host tests to check the exact integer conversions.
 */
typedef struct {
    int16_t ring[EMU_AUDIO_RING_FRAMES * EMU_AUDIO_CHANNELS];
    uint32_t head;
    uint32_t tail;
    uint64_t dropped_frames;
    unsigned underruns;
    bool primed;
    int32_t gain_q15;
    emu_audio_resampler_t resampler;
} emu_audio_core_t;

void emu_audio_core_reset(emu_audio_core_t *core, unsigned source_rate);
void emu_audio_core_push(emu_audio_core_t *core, const int16_t *stereo,
                         size_t frames);
unsigned emu_audio_core_available(const emu_audio_core_t *core);
uint32_t emu_audio_core_frame_period(const emu_audio_core_t *core,
                                     uint32_t nominal_us);
unsigned emu_audio_core_read(emu_audio_core_t *core, int16_t *stereo,
                             unsigned max_frames);
/* Fill one hardware period, including silence during prebuffering. */
void emu_audio_core_render(emu_audio_core_t *core, int16_t *stereo,
                           unsigned volume_pct);
uint32_t emu_audio_volume_q15(unsigned percent);
void emu_audio_apply_volume(int16_t *samples, size_t sample_count,
                            int32_t *current_q15, int32_t target_q15);
