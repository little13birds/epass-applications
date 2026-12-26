#include "audio_core.h"

#include <string.h>

static void ring_emit(emu_audio_core_t *core, int16_t left, int16_t right)
{
    if (core->head - core->tail >= EMU_AUDIO_RING_FRAMES) {
        core->dropped_frames++;
        return;
    }
    unsigned slot = core->head & EMU_AUDIO_RING_MASK;
    core->ring[slot * 2u + 0u] = left;
    core->ring[slot * 2u + 1u] = right;
    core->head++;
}

void emu_audio_core_reset(emu_audio_core_t *core, unsigned source_rate)
{
    if (!core)
        return;
    core->head = 0;
    core->tail = 0;
    core->dropped_frames = 0;
    core->underruns = 0;
    core->primed = false;
    core->gain_q15 = 0;
    memset(&core->resampler, 0, sizeof(core->resampler));
    /* Invalid metadata keeps audio silent-safe: treat it as already 48k. */
    core->resampler.source_rate = source_rate ? source_rate : EMU_AUDIO_RATE;
    core->resampler.bypass = core->resampler.source_rate == EMU_AUDIO_RATE;
    core->resampler.step_q20 =
        (uint32_t)(((uint64_t)core->resampler.source_rate << 20) /
                   EMU_AUDIO_RATE);
}

/* Quadratic perceptual taper in Q15: 0% -> 0, 20% -> ~-28 dB, 100% -> 0 dB. */
uint32_t emu_audio_volume_q15(unsigned percent)
{
    if (percent > 100u)
        percent = 100u;
    return (percent * percent * 32768u + 5000u) / 10000u;
}

void emu_audio_apply_volume(int16_t *samples, size_t sample_count,
                            int32_t *current_q15, int32_t target_q15)
{
    if (!samples || !sample_count || !current_q15)
        return;
    int32_t gain = *current_q15;
    for (size_t i = 0; i < sample_count; ++i) {
        if (gain < target_q15) {
            int32_t step = (target_q15 - gain) / 32;
            gain += step > 0 ? step : 1;
        } else if (gain > target_q15) {
            int32_t step = (gain - target_q15) / 32;
            gain -= step > 0 ? step : 1;
        }
        int32_t scaled = (int32_t)(((int64_t)samples[i] * gain) >> 15);
        if (scaled > 32767)
            scaled = 32767;
        else if (scaled < -32768)
            scaled = -32768;
        samples[i] = (int16_t)scaled;
    }
    *current_q15 = gain;
}

void emu_audio_core_push(emu_audio_core_t *core, const int16_t *stereo,
                         size_t frames)
{
    if (!core || !stereo || !frames)
        return;
    emu_audio_resampler_t *r = &core->resampler;
    if (r->bypass || r->source_rate == 0) {
        for (size_t i = 0; i < frames; ++i)
            ring_emit(core, stereo[i * 2u], stereo[i * 2u + 1u]);
        return;
    }

    /*
     * Q20 phase accumulator (one integer input frame == 1<<20). Each incoming
     * frame completes the interpolation window [prev, current]; no division
     * or soft-float occurs in this per-sample path. If source_rate exceeds the
     * output rate, the leftover phase skips source frames naturally. Starting
     * with the first frame as prev delays output by one source frame; the
     * unfinished tail at the end of a session is intentionally discarded.
     */
    const uint32_t ONE = 1u << 20;
    for (size_t i = 0; i < frames; ++i) {
        int16_t cur_l = stereo[i * 2u + 0u];
        int16_t cur_r = stereo[i * 2u + 1u];
        if (!r->have_prev) {
            r->prev_l = cur_l;
            r->prev_r = cur_r;
            r->have_prev = true;
            continue;
        }
        while (r->phase_q20 < ONE) {
            uint32_t frac = r->phase_q20;
            int32_t dl = (int32_t)cur_l - (int32_t)r->prev_l;
            int32_t dr = (int32_t)cur_r - (int32_t)r->prev_r;
            int16_t out_l = (int16_t)((int32_t)r->prev_l +
                (int32_t)(((int64_t)dl * (int64_t)frac) >> 20));
            int16_t out_r = (int16_t)((int32_t)r->prev_r +
                (int32_t)(((int64_t)dr * (int64_t)frac) >> 20));
            ring_emit(core, out_l, out_r);
            r->phase_q20 += r->step_q20;
        }
        r->phase_q20 -= ONE;
        r->prev_l = cur_l;
        r->prev_r = cur_r;
    }
}

unsigned emu_audio_core_available(const emu_audio_core_t *core)
{
    if (!core)
        return 0;
    return core->head - core->tail;
}

uint32_t emu_audio_core_frame_period(const emu_audio_core_t *core,
                                     uint32_t nominal_us)
{
    /* Small clock differences accumulate even with a stable video cadence.
     * Steer the producer by at most 1% and leave the output rate fixed. */
    unsigned queued = emu_audio_core_available(core);
    if (queued < EMU_AUDIO_PREROLL_FRAMES - EMU_AUDIO_PERIOD_FRAMES)
        return nominal_us - nominal_us / 100u;
    if (queued > EMU_AUDIO_PREROLL_FRAMES + EMU_AUDIO_PERIOD_FRAMES)
        return nominal_us + nominal_us / 100u;
    return nominal_us;
}

unsigned emu_audio_core_read(emu_audio_core_t *core, int16_t *stereo,
                             unsigned max_frames)
{
    if (!core || !stereo || !max_frames)
        return 0;
    unsigned available = core->head - core->tail;
    unsigned count = available < max_frames ? available : max_frames;
    for (unsigned i = 0; i < count; ++i) {
        unsigned slot = core->tail & EMU_AUDIO_RING_MASK;
        stereo[i * 2u + 0u] = core->ring[slot * 2u + 0u];
        stereo[i * 2u + 1u] = core->ring[slot * 2u + 1u];
        core->tail++;
    }
    return count;
}

void emu_audio_core_render(emu_audio_core_t *core, int16_t *stereo,
                           unsigned volume_pct)
{
    const unsigned period = EMU_AUDIO_PERIOD_FRAMES;
    const unsigned channels = EMU_AUDIO_CHANNELS;
    const unsigned available = emu_audio_core_available(core);
    if (!core->primed && available >= EMU_AUDIO_PREROLL_FRAMES)
        core->primed = true;
    if (!core->primed) {
        memset(stereo, 0, period * channels * sizeof(*stereo));
        return;
    }

    unsigned frames = emu_audio_core_read(core, stereo, period);
    emu_audio_apply_volume(stereo, frames * channels, &core->gain_q15,
                           (int32_t)emu_audio_volume_q15(volume_pct));
    /* If the next period would run dry, fade the last 2 ms and keep the
     * remaining samples queued. Never alternate short bursts with zeros. */
    if (available >= period * 2u)
        return;
    const unsigned fade = EMU_AUDIO_RATE / 500u;
    for (unsigned i = 0; i < fade; ++i) {
        unsigned pos = (period - fade + i) * channels;
        int weight = (int)(fade - 1u - i);
        for (unsigned ch = 0; ch < channels; ++ch)
            stereo[pos + ch] = (int16_t)(stereo[pos + ch] * weight / (int)fade);
    }
    core->primed = false;
    core->gain_q15 = 0;
    core->underruns++;
}
