#include "iv_decode.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        ++failures; \
    } \
} while (0)

static void write_le16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xffu);
    p[1] = (uint8_t)((v >> 8) & 0xffu);
}

static void write_le32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xffu);
    p[1] = (uint8_t)((v >> 8) & 0xffu);
    p[2] = (uint8_t)((v >> 16) & 0xffu);
    p[3] = (uint8_t)((v >> 24) & 0xffu);
}

static void test_bmp_streaming(void)
{
    const char *path = "test_iv_grad.bmp";
    const int w = 2000, h = 1000;
    const size_t stride = ((size_t)w * 3u + 3u) & ~3u;
    uint8_t hdr[54] = {0};
    hdr[0] = 'B'; hdr[1] = 'M';
    write_le32(hdr + 2, (uint32_t)(54u + stride * (size_t)h));
    write_le32(hdr + 10, 54u);
    write_le32(hdr + 14, 40u);
    write_le32(hdr + 18, (uint32_t)w);
    write_le32(hdr + 22, (uint32_t)h); /* bottom-up */
    write_le16(hdr + 26, 1u);
    write_le16(hdr + 28, 24u);

    FILE *f = fopen(path, "wb");
    CHECK(f != NULL);
    if (!f) return;
    fwrite(hdr, 1, 54, f);
    uint8_t *row = calloc(1, stride);
    CHECK(row != NULL);
    for (int fy = 0; fy < h; ++fy) {
        /* Top row (fy=h-1) = pure red; bottom band (fy<4) = pure blue. */
        uint8_t r = (uint8_t)(fy == h - 1 ? 255 : 0);
        uint8_t b = (uint8_t)(fy < 4 ? 255 : 0);
        for (int x = 0; x < w; ++x) {
            row[x * 3 + 0] = b;
            row[x * 3 + 1] = 0;
            row[x * 3 + 2] = r;
        }
        fwrite(row, 1, stride, f);
    }
    free(row);
    fclose(f);

    iv_img_info_t info;
    CHECK(iv_probe_image(path, &info));
    CHECK(info.format == IV_FMT_BMP && info.width == w && info.height == h);

    iv_decoded_t img;
    char err[96] = {0};
    CHECK(iv_decode_preview_rgb565(path, 500, &img, err, sizeof(err)));
    CHECK(img.width == 500 && img.height == 250 && img.downsampled);
    /* Top-left (y=0) must be pure red (0xF800); bottom-left must be pure blue (0x001F). */
    CHECK(img.pixels[0] == 0xf800u);
    CHECK(img.pixels[(img.height - 1) * img.width] == 0x001fu);
    iv_decoded_free(&img);
    remove(path);

    /* 32-bit top-down BMP sanity check. */
    const char *path32 = "test_iv_32.bmp";
    const int w32 = 16, h32 = 8;
    const size_t st32 = (size_t)w32 * 4u;
    memset(hdr, 0, sizeof(hdr));
    hdr[0] = 'B'; hdr[1] = 'M';
    write_le32(hdr + 2, (uint32_t)(54u + st32 * (size_t)h32));
    write_le32(hdr + 10, 54u);
    write_le32(hdr + 14, 40u);
    write_le32(hdr + 18, (uint32_t)w32);
    write_le32(hdr + 22, (uint32_t)(-(int32_t)h32)); /* top-down */
    write_le16(hdr + 26, 1u);
    write_le16(hdr + 28, 32u);
    f = fopen(path32, "wb");
    CHECK(f != NULL);
    if (f) {
        fwrite(hdr, 1, 54, f);
        uint8_t px[4] = {0, 255, 0, 255}; /* pure green */
        for (int i = 0; i < w32 * h32; ++i)
            fwrite(px, 1, 4, f);
        fclose(f);
        CHECK(iv_decode_preview_rgb565(path32, 1024, &img, err, sizeof(err)));
        CHECK(img.width == w32 && img.height == h32 && !img.downsampled);
        CHECK(img.pixels[0] == 0x07e0u);
        iv_decoded_free(&img);
        remove(path32);
    }
}

static void test_scale_and_exif(void)
{
    CHECK(iv_choose_jpeg_scale_num(800, 600, 1024) == 8);
    CHECK(iv_choose_jpeg_scale_num(2932, 4096, 1024) == 2); /* 2/8 = 1/4 -> 733x1024 */
    CHECK(iv_choose_jpeg_scale_num(6000, 8000, 1024) == 1); /* 1/8 -> 750x1000 */

    int ow = 0, oh = 0;
    iv_fit_dimensions(2932, 4096, 1024, &ow, &oh);
    CHECK(oh == 1024 && ow == 733);

    int rx = 0, ry = 0;
    iv_exif_map_to_raw(6, 4000, 3000, 0, 0, &rx, &ry);
    CHECK(rx == 0 && ry == 2999);
}

static void test_synthetic_png_gif_probe(void)
{
    const char *png_p = "test_iv_hdr.png";
    uint8_t png[24] = {0x89,'P','N','G','\r','\n',0x1a,'\n',0,0,0,13,'I','H','D','R',
                       0,0,0x04,0x00, 0,0,0x02,0x00}; /* 1024x512 */
    FILE *f = fopen(png_p, "wb");
    if (f) {
        fwrite(png, 1, sizeof(png), f);
        fclose(f);
        iv_img_info_t info;
        CHECK(iv_probe_image(png_p, &info));
        CHECK(info.format == IV_FMT_PNG && info.width == 1024 && info.height == 512);
        remove(png_p);
    }

    const char *gif_p = "test_iv_hdr.gif";
    uint8_t gif[10] = {'G','I','F','8','9','a', 0x40,0x01, 0xf0,0x00}; /* 320x240 */
    f = fopen(gif_p, "wb");
    if (f) {
        fwrite(gif, 1, sizeof(gif), f);
        fclose(f);
        iv_img_info_t info;
        CHECK(iv_probe_image(gif_p, &info));
        CHECK(info.format == IV_FMT_GIF && info.width == 320 && info.height == 240);
        remove(gif_p);
    }
}

static void test_real_desktop_jpeg(void)
{
    const char *jp = getenv("IV_TEST_JPEG");
    if (!jp || !*jp) {
        printf("INFO: IV_TEST_JPEG unset, skipping real probe\n");
        return;
    }
    FILE *probe = fopen(jp, "rb");
    if (!probe) {
        printf("INFO: IV_TEST_JPEG absent, skipping real probe\n");
        return;
    }
    fclose(probe);

    iv_img_info_t info;
    CHECK(iv_probe_image(jp, &info));
    CHECK(info.format == IV_FMT_JPEG);
    int scale_num = iv_choose_jpeg_scale_num(info.width, info.height, IV_PREVIEW_MAX_DIM);
    int dw = (info.oriented_w * scale_num + 7) / 8;
    int dh = (info.oriented_h * scale_num + 7) / 8;
    double mb = (double)((size_t)dw * (size_t)dh * 2u) / 1048576.0;
    printf("REAL JPEG: raw=%dx%d exif=%d oriented=%dx%d -> libjpeg %d/8 (%dx%d, %.2f MB RGB565)\n",
           info.width, info.height, info.exif_orient, info.oriented_w, info.oriented_h,
           scale_num, dw, dh, mb);
    CHECK(info.oriented_w == 2932 && info.oriented_h == 4096);
    CHECK(scale_num == 2); /* 1/4 IDCT downsample */
    CHECK(mb < 2.0);
}

int main(void)
{
    test_scale_and_exif();
    test_bmp_streaming();
    test_synthetic_png_gif_probe();
    test_real_desktop_jpeg();
    if (failures) {
        fprintf(stderr, "test_iv_decode: %d failure(s)\n", failures);
        return EXIT_FAILURE;
    }
    printf("test_iv_decode: PASS\n");
    return EXIT_SUCCESS;
}
