#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio_core.h"

static int failures;
#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        ++failures; \
    } \
} while (0)

static void push_constant(emu_audio_core_t *core, unsigned frames, int16_t l,
                          int16_t r)
{
    int16_t in[256 * 2];
    for (unsigned i = 0; i < 256; ++i) {
        in[i * 2] = l;
        in[i * 2 + 1] = r;
    }
    while (frames) {
        unsigned part = frames < 256 ? frames : 256;
        emu_audio_core_push(core, in, part);
        frames -= part;
    }
}

static uint64_t expected_output(unsigned source_rate, unsigned input_frames)
{
    if (source_rate == EMU_AUDIO_RATE)
        return input_frames;
    if (input_frames < 2)
        return 0;
    /* Outputs n*source_rate < (input_frames-1)*48000. */
    uint64_t span = (uint64_t)(input_frames - 1) * EMU_AUDIO_RATE;
    return (span + source_rate - 1) / source_rate;
}

static void test_bypass(void)
{
    emu_audio_core_t *core = calloc(1, sizeof(*core));
    CHECK(core != NULL);
    if (!core)
        return;
    emu_audio_core_reset(core, EMU_AUDIO_RATE);
    CHECK(core->resampler.bypass);

    enum { N = 20000, CHUNK = 1000 };
    int16_t in[CHUNK * 2];
    int16_t out[EMU_AUDIO_RING_FRAMES * 2];
    unsigned total = 0;
    unsigned bad = 0;
    for (unsigned base = 0; base < N; base += CHUNK) {
        emu_audio_core_push(core, in, 0); /* no-op must be safe */
        for (unsigned i = 0; i < CHUNK; ++i) {
            in[i * 2] = (int16_t)((base + i) % 32000);
            in[i * 2 + 1] = (int16_t)(-(int)((base + i) % 31000));
        }
        emu_audio_core_push(core, in, CHUNK);
        unsigned got = emu_audio_core_read(core, out, EMU_AUDIO_RING_FRAMES);
        for (unsigned i = 0; i < got; ++i) {
            unsigned index = total + i;
            if (out[i * 2] != (int16_t)(index % 32000) ||
                out[i * 2 + 1] != (int16_t)(-(int)(index % 31000)))
                ++bad;
        }
        total += got;
    }
    CHECK(total == N && bad == 0);
    CHECK(core->dropped_frames == 0);

    /* Fill the ring, verify bounded drop, then wrap by freeing room. */
    emu_audio_core_reset(core, EMU_AUDIO_RATE);
    push_constant(core, EMU_AUDIO_RING_FRAMES + 17, 1111, -2222);
    CHECK(core->dropped_frames == 17);
    CHECK(emu_audio_core_available(core) == EMU_AUDIO_RING_FRAMES);
    unsigned got = emu_audio_core_read(core, out, EMU_AUDIO_RING_FRAMES);
    CHECK(got == EMU_AUDIO_RING_FRAMES);
    unsigned same = 0;
    for (unsigned i = 0; i < got; ++i)
        same += (out[i * 2] == 1111 && out[i * 2 + 1] == -2222);
    CHECK(same == got);
    push_constant(core, 3, 7, 8);
    got = emu_audio_core_read(core, out, EMU_AUDIO_RING_FRAMES);
    CHECK(got == 3 && out[0] == 7 && out[1] == 8 &&
          out[4] == 7 && out[5] == 8);

    /* Zero/invalid rate is treated as safe bypass. */
    emu_audio_core_reset(core, 0);
    CHECK(core->resampler.bypass);
    push_constant(core, 2, 123, 456);
    CHECK(emu_audio_core_read(core, out, 10) == 2);
    free(core);
}

static void test_fractional_rates(void)
{
    emu_audio_core_t *core = calloc(1, sizeof(*core));
    CHECK(core != NULL);
    if (!core)
        return;
    int16_t out[EMU_AUDIO_RING_FRAMES * 2];
    const unsigned rates[] = {32768, 65536, 44100};
    for (unsigned k = 0; k < sizeof(rates) / sizeof(rates[0]); ++k) {
        unsigned rate = rates[k];
        const unsigned n = 4096;
        emu_audio_core_reset(core, rate);
        CHECK(!core->resampler.bypass);
        push_constant(core, n, 1234, -2345);
        uint64_t expected = expected_output(rate, n);
        CHECK(emu_audio_core_available(core) == expected);
        unsigned got = emu_audio_core_read(core, out, EMU_AUDIO_RING_FRAMES);
        CHECK(got == expected);
        unsigned bad = 0;
        for (unsigned i = 0; i < got; ++i)
            bad += (out[i * 2] != 1234 || out[i * 2 + 1] != -2345);
        CHECK(bad == 0);
        CHECK(core->dropped_frames == 0);
        printf("audio: %u Hz -> 48000: %u input frames = %u output frames\n",
               rate, n, got);
    }

    /* 32768 -> 48000 exact linear interpolation: x0=0, x1=30000. */
    emu_audio_core_reset(core, 32768);
    const int16_t pair0[2] = {0, 0};
    const int16_t pair1[2] = {30000, -30000};
    emu_audio_core_push(core, pair0, 1);
    CHECK(emu_audio_core_available(core) == 0);
    emu_audio_core_push(core, pair1, 1);
    CHECK(emu_audio_core_available(core) == 2);
    CHECK(emu_audio_core_read(core, out, 8) == 2);
    CHECK(out[0] == 0 && out[1] == 0);
    /* Right shift is arithmetic on the target: positive 20479, negative -20480. */
    CHECK(out[2] == 20479 && out[3] == -20480);

    /* Reset drops pending output and restarts the one-sample prime. */
    emu_audio_core_reset(core, 32768);
    push_constant(core, 10, 5, 6);
    CHECK(emu_audio_core_available(core) > 0);
    emu_audio_core_reset(core, 32768);
    CHECK(emu_audio_core_available(core) == 0);
    emu_audio_core_push(core, pair0, 1);
    emu_audio_core_push(core, pair1, 1);
    CHECK(emu_audio_core_available(core) == 2);
    CHECK(emu_audio_core_read(core, out, 8) == 2);
    CHECK(out[2] == 20479);
    free(core);
}

static void test_volume_scaling(void)
{
    CHECK(emu_audio_volume_q15(0) == 0u);
    CHECK(emu_audio_volume_q15(100) == 32768u);
    CHECK(emu_audio_volume_q15(150) == 32768u);
    uint32_t vdef = emu_audio_volume_q15(EMU_AUDIO_DEFAULT_VOLUME);
    CHECK(vdef > 0u && vdef < emu_audio_volume_q15(100));
    uint32_t v20 = emu_audio_volume_q15(20);
    CHECK(v20 > 0u && v20 < vdef);

    int16_t buf[64];
    for (int i = 0; i < 64; ++i)
        buf[i] = 20000;
    int32_t cur = 0;
    emu_audio_apply_volume(buf, 64, &cur, (int32_t)v20);
    CHECK(cur > 0 && cur <= (int32_t)v20);
    CHECK(buf[0] < buf[63]);
    CHECK(buf[63] > 0 && buf[63] < 2000);

    for (int i = 0; i < 64; ++i)
        buf[i] = 20000;
    emu_audio_apply_volume(buf, 64, &cur, 0);
    CHECK(cur < (int32_t)v20);
}

static void test_period_jitter(void)
{
    emu_audio_core_t *core = calloc(1, sizeof(*core));
    CHECK(core != NULL);
    if (!core)
        return;
    int16_t out[EMU_AUDIO_PERIOD_FRAMES * 2];
    emu_audio_core_reset(core, 48000);
    /* One game frame every 16.7 ms, with a delayed frame every 6 frames.
     * The writer still consumes a 512-frame period every 10.7 ms. */
    unsigned next = 0;
    for (unsigned period = 0; period < 600; ++period) {
        unsigned elapsed = period * EMU_AUDIO_PERIOD_FRAMES;
        while (next * 800u + (next % 6u == 3 ? 640u : 0u) <= elapsed) {
            push_constant(core, 800, 12000, -12000);
            ++next;
        }
        emu_audio_core_render(core, out, 100);
        if (period >= 8)
            CHECK(out[0] == 12000 && out[1023] == -12000);
    }
    CHECK(core->underruns == 0 && core->dropped_frames == 0);
    /* A real stall fades out once, keeps the tail and waits for a refill. */
    while (core->primed)
        emu_audio_core_render(core, out, 100);
    CHECK(core->underruns == 1 && out[1022] == 0 && out[1023] == 0);
    unsigned tail = emu_audio_core_available(core);
    emu_audio_core_render(core, out, 100);
    CHECK(out[0] == 0 && emu_audio_core_available(core) == tail);
    push_constant(core, EMU_AUDIO_PREROLL_FRAMES - tail, 12000, -12000);
    emu_audio_core_render(core, out, 100);
    CHECK(out[0] > 0 && out[0] < 12000 && out[1023] == -12000);
    free(core);
}

int main(void)
{
    test_bypass();
    test_fractional_rates();
    test_volume_scaling();
    test_period_jitter();
    if (failures) {
        fprintf(stderr, "test_audio_host: %d failure(s)\n", failures);
        return EXIT_FAILURE;
    }
    printf("test_audio_host: PASS\n");
    return EXIT_SUCCESS;
}
