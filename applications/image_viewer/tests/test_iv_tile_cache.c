#include "iv_tile_cache.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
static double now_ms(void)
{
    LARGE_INTEGER freq, count;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&count);
    return (double)count.QuadPart * 1000.0 / (double)freq.QuadPart;
}
#else
#include <time.h>
static double now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1000000.0;
}
#endif

static int failures;
#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        ++failures; \
    } \
} while (0)

enum {
    SRC_W = 733,
    SRC_H = 1024,
    FB_W = 360,
    FB_H = 640,
};

static uint16_t src_img[SRC_W * SRC_H];
static uint16_t fb_cached[FB_W * FB_H];
static uint16_t fb_direct[FB_W * FB_H];

static void fill_pattern(void)
{
    for (int y = 0; y < SRC_H; ++y) {
        for (int x = 0; x < SRC_W; ++x) {
            uint16_t r = (uint16_t)((x * 31) / SRC_W);
            uint16_t g = (uint16_t)((y * 63) / SRC_H);
            uint16_t b = (uint16_t)(((x ^ y) >> 2) & 31);
            src_img[y * SRC_W + x] = (uint16_t)((r << 11) | (g << 5) | b);
        }
    }
}

static void test_correctness(void)
{
    iv_tile_cache_t tc;
    CHECK(iv_tile_cache_init(&tc, 0x0000u));

    iv_view_t v;
    iv_view_init(&v, FB_W, FB_H);
    iv_view_set_image(&v, SRC_W, SRC_H);

    for (int rot_i = 0; rot_i < 4; ++rot_i) {
        if (rot_i > 0)
            iv_view_rotate_cw(&v);
        iv_view_zoom_at(&v, 2.5f, 180.0f, 320.0f);
        iv_view_pan(&v, 80.0f, -110.0f);

        iv_render_direct_rgb565(src_img, SRC_W, SRC_H, &v, 0x0000u,
                                fb_direct, FB_W, FB_H, FB_W);
        int rem = iv_tile_cache_compose(&tc, src_img, SRC_W, SRC_H, &v,
                                        fb_cached, FB_W, FB_H, FB_W, 0);
        CHECK(rem == 0);
        CHECK(memcmp(fb_direct, fb_cached, sizeof(fb_direct)) == 0);

        /* Pan back & forth: must stay pixel-exact across toroidal slot reuse. */
        iv_view_pan(&v, -210.0f, 260.0f);
        iv_render_direct_rgb565(src_img, SRC_W, SRC_H, &v, 0x0000u,
                                fb_direct, FB_W, FB_H, FB_W);
        rem = iv_tile_cache_compose(&tc, src_img, SRC_W, SRC_H, &v,
                                    fb_cached, FB_W, FB_H, FB_W, 0);
        CHECK(rem == 0);
        CHECK(memcmp(fb_direct, fb_cached, sizeof(fb_direct)) == 0);
    }

    /* Incremental budget: 1 tile rendered per frame until fully cached. */
    iv_tile_cache_invalidate(&tc);
    iv_view_set_image(&v, SRC_W, SRC_H);
    iv_view_zoom_at(&v, 3.0f, 180.0f, 320.0f);
    iv_tile_cache_reset_stats(&tc);
    int rem = iv_tile_cache_compose(&tc, src_img, SRC_W, SRC_H, &v,
                                    fb_cached, FB_W, FB_H, FB_W, 1);
    CHECK(tc.stats.tiles_rendered == 1);
    int steps = 1;
    while (rem > 0 && steps < 20) {
        rem = iv_tile_cache_compose(&tc, src_img, SRC_W, SRC_H, &v,
                                    fb_cached, FB_W, FB_H, FB_W, 1);
        steps++;
    }
    CHECK(rem == 0);
    iv_render_direct_rgb565(src_img, SRC_W, SRC_H, &v, 0x0000u,
                            fb_direct, FB_W, FB_H, FB_W);
    CHECK(memcmp(fb_direct, fb_cached, sizeof(fb_direct)) == 0);

    /* Edge case 1: exact unzoomed Fit (negative world coordinates / letterbox). */
    iv_view_set_image(&v, SRC_W, SRC_H);
    iv_render_direct_rgb565(src_img, SRC_W, SRC_H, &v, 0x1234u,
                            fb_direct, FB_W, FB_H, FB_W);
    tc.bg_color = 0x1234u;
    iv_tile_cache_invalidate(&tc);
    rem = iv_tile_cache_compose(&tc, src_img, SRC_W, SRC_H, &v,
                                fb_cached, FB_W, FB_H, FB_W, 0);
    CHECK(rem == 0);
    CHECK(memcmp(fb_direct, fb_cached, sizeof(fb_direct)) == 0);

    /* Edge case 2: exact tile boundary straddle (world_x0 = 239, 240; world_y0 = 319, 320). */
    tc.bg_color = 0x0000u;
    iv_tile_cache_invalidate(&tc);
    iv_view_set_image(&v, SRC_W, SRC_H);
    iv_view_zoom_at(&v, 4.0f, 180.0f, 320.0f);
    const int bx[] = {-200, 0, 239, 240, 479, 480};
    for (int i = 0; i < 6; ++i) {
        v.pan_x = (float)bx[i];
        v.pan_y = (float)(bx[i] - 80);
        iv_view_clamp(&v);
        iv_render_direct_rgb565(src_img, SRC_W, SRC_H, &v, 0x0000u,
                                fb_direct, FB_W, FB_H, FB_W);
        rem = iv_tile_cache_compose(&tc, src_img, SRC_W, SRC_H, &v,
                                    fb_cached, FB_W, FB_H, FB_W, 0);
        CHECK(rem == 0);
        CHECK(memcmp(fb_direct, fb_cached, sizeof(fb_direct)) == 0);
    }

    /* Edge case 3: 1x1 tiny source image & NULL guard safety. */
    uint16_t one_px = 0xf81fu;
    iv_view_set_image(&v, 1, 1);
    iv_tile_cache_invalidate(&tc);
    iv_render_direct_rgb565(&one_px, 1, 1, &v, 0x0000u, fb_direct, FB_W, FB_H, FB_W);
    rem = iv_tile_cache_compose(&tc, &one_px, 1, 1, &v, fb_cached, FB_W, FB_H, FB_W, 0);
    CHECK(rem == 0);
    CHECK(memcmp(fb_direct, fb_cached, sizeof(fb_direct)) == 0);
    CHECK(iv_tile_cache_compose(NULL, &one_px, 1, 1, &v, fb_cached, FB_W, FB_H, FB_W, 0) == 0);

    iv_tile_cache_destroy(&tc);
}

static void benchmark_pan(void)
{
    /* Realistic 120-frame pan trajectory (back-and-forth inspection + sweep)
     * on the 733x1024 preview decoded from a 2932x4096 phone JPEG at 2.5x zoom. */
    enum { FRAMES = 120 };
    iv_view_t v;
    iv_view_init(&v, FB_W, FB_H);
    iv_view_set_image(&v, SRC_W, SRC_H);
    iv_view_zoom_at(&v, 2.5f, 180.0f, 320.0f);

    double t0 = now_ms();
    uint64_t direct_pixels = 0;
    for (int f = 0; f < FRAMES; ++f) {
        float px = sinf((float)f * 0.14f) * 140.0f;
        float py = cosf((float)f * 0.09f) * 260.0f;
        v.pan_x = px;
        v.pan_y = py;
        iv_view_clamp(&v);
        iv_render_direct_rgb565(src_img, SRC_W, SRC_H, &v, 0x0000u,
                                fb_direct, FB_W, FB_H, FB_W);
        direct_pixels += (uint64_t)FB_W * (uint64_t)FB_H;
    }
    double direct_ms = now_ms() - t0;

    iv_tile_cache_t tc;
    CHECK(iv_tile_cache_init(&tc, 0x0000u));
    iv_tile_cache_reset_stats(&tc);

    t0 = now_ms();
    for (int f = 0; f < FRAMES; ++f) {
        float px = sinf((float)f * 0.14f) * 140.0f;
        float py = cosf((float)f * 0.09f) * 260.0f;
        v.pan_x = px;
        v.pan_y = py;
        iv_view_clamp(&v);
        iv_tile_cache_compose(&tc, src_img, SRC_W, SRC_H, &v,
                              fb_cached, FB_W, FB_H, FB_W, 0);
    }
    double cached_ms = now_ms() - t0;

    uint64_t total_lookups = tc.stats.cache_hits + tc.stats.cache_misses;
    double hit_rate = total_lookups ? (100.0 * (double)tc.stats.cache_hits / (double)total_lookups) : 0.0;
    double render_ratio = direct_pixels ? ((double)tc.stats.pixels_rendered / (double)direct_pixels) : 0.0;
    double speedup = cached_ms > 0.001 ? (direct_ms / cached_ms) : 0.0;

    printf("BENCH %d frames (733x1024 @ 2.5x zoom, 360x640 viewport):\n", FRAMES);
    printf("  Direct uncached:  %.2f ms total (%.3f ms/frame) | rendered %llu px\n",
           direct_ms, direct_ms / FRAMES, (unsigned long long)direct_pixels);
    printf("  3x3 Tile Cache:   %.2f ms total (%.3f ms/frame) | rendered %llu px (%llu tiles)\n",
           cached_ms, cached_ms / FRAMES,
           (unsigned long long)tc.stats.pixels_rendered,
           (unsigned long long)tc.stats.tiles_rendered);
    printf("  Hit rate: %.1f%% (%llu/%llu) | Render work: %.1f%% of baseline | Speedup: %.2fx\n",
           hit_rate,
           (unsigned long long)tc.stats.cache_hits,
           (unsigned long long)total_lookups,
           render_ratio * 100.0,
           speedup);
    printf("  Total copied to viewport: %.2f MiB (%.1f KiB/frame)\n",
           (double)tc.stats.bytes_copied / 1048576.0,
           (double)tc.stats.bytes_copied / (1024.0 * FRAMES));

    /* Sanity: tile cache must dramatically cut redundant pixel rendering. */
    CHECK(tc.stats.pixels_rendered < direct_pixels / 4);
    CHECK(hit_rate > 90.0);
    iv_tile_cache_destroy(&tc);
}

int main(void)
{
    fill_pattern();
    test_correctness();
    benchmark_pan();
    if (failures) {
        fprintf(stderr, "test_iv_tile_cache: %d failure(s)\n", failures);
        return EXIT_FAILURE;
    }
    printf("test_iv_tile_cache: PASS\n");
    return EXIT_SUCCESS;
}
