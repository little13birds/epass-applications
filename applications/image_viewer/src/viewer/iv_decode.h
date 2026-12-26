#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    IV_FMT_UNKNOWN = 0,
    IV_FMT_JPEG,
    IV_FMT_PNG,
    IV_FMT_BMP,
    IV_FMT_GIF,
} iv_img_format_t;

typedef struct {
    iv_img_format_t format;
    int width;          /* raw coded width */
    int height;         /* raw coded height */
    int oriented_w;     /* width after EXIF orientation */
    int oriented_h;     /* height after EXIF orientation */
    int exif_orient;    /* EXIF Orientation 1..8 (1 = upright) */
    uint64_t file_size;
} iv_img_info_t;

typedef struct {
    uint16_t *pixels;   /* RGB565 tightly packed (stride = width * 2) */
    int width;          /* decoded buffer width (after orientation) */
    int height;         /* decoded buffer height (after orientation) */
    int orig_w;         /* oriented original width */
    int orig_h;         /* oriented original height */
    int exif_orient;
    int scale_num;      /* approximate decode ratio numerator */
    int scale_denom;    /* approximate decode ratio denominator */
    iv_img_format_t format;
    bool downsampled;
} iv_decoded_t;

/* Default memory-safe preview budget for F1C200S (64 MB RAM):
 * 1024 px max edge -> <= ~2 MB RGB565 for square, ~1.43 MB for 2932x4096. */
enum {
    IV_PREVIEW_MAX_DIM = 1024,
    IV_GIF_MAX_DIM     = 1024,
    IV_MAX_CODED_DIM   = 16384,
};

const char *iv_format_name(iv_img_format_t fmt);

/* Header-only probe (reads metadata without decoding full bitmap). */
bool iv_probe_image(const char *path, iv_img_info_t *info);

/* Compute the best JPEG IDCT scale_num/8 (1,2,4,8 -> 1/8,1/4,1/2,1/1) that
 * keeps output <= max_dim on the longest edge while remaining sharp. */
int iv_choose_jpeg_scale_num(int raw_w, int raw_h, int max_dim);

/* Compute output dimensions fitting (w, h) inside max_dim preserving aspect. */
void iv_fit_dimensions(int w, int h, int max_dim, int *out_w, int *out_h);

/* Map an oriented pixel coordinate (ox, oy) back to raw pixel (rx, ry). */
void iv_exif_map_to_raw(int orient, int raw_w, int raw_h, int ox, int oy,
                        int *rx, int *ry);

/* Decode a memory-safe RGB565 preview (downsampled + EXIF-oriented).
 * Supports libjpeg (if IV_HAVE_LIBJPEG), libpng (if IV_HAVE_LIBPNG), and
 * built-in streaming BMP (24/32-bit uncompressed). */
bool iv_decode_preview_rgb565(const char *path, int max_dim,
                              iv_decoded_t *out, char *err, size_t err_cap);

/* Reuse a successful iv_probe_image result for the same file. */
bool iv_decode_probed_rgb565(const char *path, const iv_img_info_t *info, int max_dim,
                             iv_decoded_t *out, char *err, size_t err_cap);

void iv_decoded_free(iv_decoded_t *img);

static inline uint16_t iv_rgb888_to_rgb565(uint8_t r, uint8_t g, uint8_t b)
{
    return (uint16_t)(((uint16_t)(r & 0xf8u) << 8) |
                      ((uint16_t)(g & 0xfcu) << 3) |
                      ((uint16_t)(b & 0xf8u) >> 3));
}
