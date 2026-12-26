#include "iv_decode.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef IV_HAVE_LIBJPEG
#include <jpeglib.h>
#include <setjmp.h>
#endif

#ifdef IV_HAVE_LIBPNG
#include <png.h>
#include <setjmp.h>
#endif

static uint16_t read_be16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static uint32_t read_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | p[3];
}

static uint16_t read_le16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t read_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int32_t read_le32s(const uint8_t *p)
{
    return (int32_t)read_le32(p);
}

static void set_err(char *err, size_t cap, const char *msg)
{
    if (err && cap)
        snprintf(err, cap, "%s", msg ? msg : "decode error");
}

const char *iv_format_name(iv_img_format_t fmt)
{
    switch (fmt) {
    case IV_FMT_JPEG: return "JPEG";
    case IV_FMT_PNG:  return "PNG";
    case IV_FMT_BMP:  return "BMP";
    case IV_FMT_GIF:  return "GIF";
    default:          return "UNKNOWN";
    }
}

void iv_decoded_free(iv_decoded_t *img)
{
    if (!img)
        return;
    free(img->pixels);
    memset(img, 0, sizeof(*img));
}

static bool exif_swaps_axes(int orient)
{
    return orient >= 5 && orient <= 8;
}

void iv_exif_map_to_raw(int orient, int raw_w, int raw_h, int ox, int oy,
                        int *rx, int *ry)
{
    int x = ox, y = oy;
    switch (orient) {
    case 2: x = raw_w - 1 - ox; y = oy; break;
    case 3: x = raw_w - 1 - ox; y = raw_h - 1 - oy; break;
    case 4: x = ox;             y = raw_h - 1 - oy; break;
    case 5: x = oy;             y = ox; break;
    case 6: x = oy;             y = raw_h - 1 - ox; break;
    case 7: x = raw_w - 1 - oy; y = raw_h - 1 - ox; break;
    case 8: x = raw_w - 1 - oy; y = ox; break;
    case 1:
    default: x = ox; y = oy; break;
    }
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x >= raw_w) x = raw_w - 1;
    if (y >= raw_h) y = raw_h - 1;
    if (rx) *rx = x;
    if (ry) *ry = y;
}

static void exif_raw_to_oriented(int orient, int raw_w, int raw_h,
                                 int rx, int ry, int *ox, int *oy)
{
    switch (orient) {
    case 2: *ox = raw_w - 1 - rx; *oy = ry; break;
    case 3: *ox = raw_w - 1 - rx; *oy = raw_h - 1 - ry; break;
    case 4: *ox = rx;             *oy = raw_h - 1 - ry; break;
    case 5: *ox = ry;             *oy = rx; break;
    case 6: *ox = raw_h - 1 - ry; *oy = rx; break;
    case 7: *ox = raw_h - 1 - ry; *oy = raw_w - 1 - rx; break;
    case 8: *ox = ry;             *oy = raw_w - 1 - rx; break;
    case 1:
    default: *ox = rx; *oy = ry; break;
    }
}

void iv_fit_dimensions(int w, int h, int max_dim, int *out_w, int *out_h)
{
    if (w <= 0 || h <= 0) {
        if (out_w) *out_w = 0;
        if (out_h) *out_h = 0;
        return;
    }
    if (max_dim <= 0 || (w <= max_dim && h <= max_dim)) {
        if (out_w) *out_w = w;
        if (out_h) *out_h = h;
        return;
    }
    int dw, dh;
    if (w >= h) {
        dw = max_dim;
        dh = (int)(((int64_t)h * max_dim + w / 2) / w);
    } else {
        dh = max_dim;
        dw = (int)(((int64_t)w * max_dim + h / 2) / h);
    }
    if (dw < 1) dw = 1;
    if (dh < 1) dh = 1;
    if (out_w) *out_w = dw;
    if (out_h) *out_h = dh;
}

int iv_choose_jpeg_scale_num(int raw_w, int raw_h, int max_dim)
{
    int longest = raw_w > raw_h ? raw_w : raw_h;
    if (max_dim <= 0 || longest <= max_dim)
        return 8; /* 8/8 = full */
    static const int nums[] = {1, 2, 4, 8};
    /* Pick the largest IDCT fraction (1/8, 1/4, 1/2, 1/1) whose output stays
     * within a comfortable memory budget (~1.15x max_dim). */
    int chosen = 1;
    for (size_t i = 0; i < sizeof(nums) / sizeof(nums[0]); ++i) {
        int scaled = (longest * nums[i] + 7) / 8;
        if (scaled <= max_dim + max_dim / 6)
            chosen = nums[i];
    }
    return chosen;
}

static int parse_exif_orientation(const uint8_t *buf, size_t len)
{
    /* Expect "Exif\0\0" followed by TIFF header. */
    if (len < 14 || memcmp(buf, "Exif\0\0", 6) != 0)
        return 1;
    const uint8_t *tiff = buf + 6;
    size_t tlen = len - 6;
    bool le;
    if (tiff[0] == 'I' && tiff[1] == 'I')
        le = true;
    else if (tiff[0] == 'M' && tiff[1] == 'M')
        le = false;
    else
        return 1;
    uint16_t magic = le ? read_le16(tiff + 2) : read_be16(tiff + 2);
    if (magic != 42)
        return 1;
    uint32_t ifd_off = le ? read_le32(tiff + 4) : read_be32(tiff + 4);
    if ((size_t)ifd_off + 2 > tlen)
        return 1;
    uint16_t entries = le ? read_le16(tiff + ifd_off) : read_be16(tiff + ifd_off);
    size_t pos = (size_t)ifd_off + 2;
    for (uint16_t i = 0; i < entries && pos + 12 <= tlen; ++i, pos += 12) {
        uint16_t tag = le ? read_le16(tiff + pos) : read_be16(tiff + pos);
        if (tag == 0x0112u) {
            uint16_t type = le ? read_le16(tiff + pos + 2) : read_be16(tiff + pos + 2);
            if (type == 3) { /* SHORT */
                uint16_t val = le ? read_le16(tiff + pos + 8) : read_be16(tiff + pos + 8);
                if (val >= 1 && val <= 8)
                    return (int)val;
            }
            return 1;
        }
    }
    return 1;
}

static bool probe_jpeg(FILE *f, iv_img_info_t *info)
{
    uint8_t b[2];
    if (fseek(f, 2, SEEK_SET) != 0)
        return false;
    bool got_sof = false;
    bool got_exif = false;
    info->exif_orient = 1;

    while (fread(b, 1, 2, f) == 2) {
        if (b[0] != 0xffu)
            break;
        while (b[1] == 0xffu) {
            int ch = fgetc(f);
            if (ch == EOF) return got_sof;
            b[1] = (uint8_t)ch;
        }
        uint8_t marker = b[1];
        if (marker == 0xd9u || marker == 0xdau) /* EOI or SOS */
            break;
        if (marker == 0x01u || (marker >= 0xd0u && marker <= 0xd7u))
            continue;
        uint8_t len_buf[2];
        if (fread(len_buf, 1, 2, f) != 2)
            break;
        uint16_t seg_len = read_be16(len_buf);
        if (seg_len < 2)
            break;
        size_t payload = (size_t)(seg_len - 2);
        long seg_start = ftell(f);
        if (seg_start < 0)
            break;

        if (!got_exif && marker == 0xe1u && payload >= 14) {
            size_t read_n = payload < 65536u ? payload : 65536u;
            uint8_t *exif = malloc(read_n);
            if (exif) {
                if (fread(exif, 1, read_n, f) == read_n) {
                    if (read_n >= 6 && memcmp(exif, "Exif\0\0", 6) == 0) {
                        info->exif_orient = parse_exif_orientation(exif, read_n);
                        got_exif = true;
                    }
                }
                free(exif);
            }
        } else if (!got_sof &&
                   (marker == 0xc0u || marker == 0xc1u || marker == 0xc2u ||
                    marker == 0xc3u || marker == 0xc5u || marker == 0xc6u ||
                    marker == 0xc7u || marker == 0xc9u || marker == 0xcau ||
                    marker == 0xcbu) &&
                   payload >= 5) {
            uint8_t sof[5];
            if (fread(sof, 1, 5, f) == 5) {
                info->height = (int)read_be16(sof + 1);
                info->width = (int)read_be16(sof + 3);
                got_sof = (info->width > 0 && info->height > 0);
            }
        }
        if (got_sof && got_exif)
            break;
        if (fseek(f, seg_start + (long)payload, SEEK_SET) != 0)
            break;
    }
    if (!got_sof)
        return false;
    info->format = IV_FMT_JPEG;
    return true;
}

static bool probe_png(FILE *f, iv_img_info_t *info)
{
    uint8_t hdr[24];
    if (fseek(f, 0, SEEK_SET) != 0 || fread(hdr, 1, 24, f) != 24)
        return false;
    if (memcmp(hdr + 12, "IHDR", 4) != 0)
        return false;
    info->format = IV_FMT_PNG;
    info->width = (int)read_be32(hdr + 16);
    info->height = (int)read_be32(hdr + 20);
    info->exif_orient = 1;
    return info->width > 0 && info->height > 0;
}

static bool probe_bmp(FILE *f, iv_img_info_t *info)
{
    uint8_t hdr[26];
    if (fseek(f, 0, SEEK_SET) != 0 || fread(hdr, 1, 26, f) != 26)
        return false;
    uint32_t dib = read_le32(hdr + 14);
    if (dib < 12)
        return false;
    int w, h;
    if (dib == 12) {
        w = (int)read_le16(hdr + 18);
        h = (int)read_le16(hdr + 20);
    } else {
        w = read_le32s(hdr + 18);
        h = abs(read_le32s(hdr + 22));
    }
    info->format = IV_FMT_BMP;
    info->width = w;
    info->height = h;
    info->exif_orient = 1;
    return w > 0 && h > 0;
}

static bool probe_gif(FILE *f, iv_img_info_t *info)
{
    uint8_t hdr[10];
    if (fseek(f, 0, SEEK_SET) != 0 || fread(hdr, 1, 10, f) != 10)
        return false;
    info->format = IV_FMT_GIF;
    info->width = (int)read_le16(hdr + 6);
    info->height = (int)read_le16(hdr + 8);
    info->exif_orient = 1;
    return info->width > 0 && info->height > 0;
}

bool iv_probe_image(const char *path, iv_img_info_t *info)
{
    if (!path || !info)
        return false;
    memset(info, 0, sizeof(*info));
    info->exif_orient = 1;

    FILE *f = fopen(path, "rb");
    if (!f)
        return false;
    if (fseek(f, 0, SEEK_END) == 0) {
        long sz = ftell(f);
        if (sz > 0)
            info->file_size = (uint64_t)sz;
    }
    if (fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return false;
    }
    uint8_t magic[8] = {0};
    size_t got = fread(magic, 1, sizeof(magic), f);
    bool ok = false;
    if (got >= 3 && magic[0] == 0xffu && magic[1] == 0xd8u && magic[2] == 0xffu)
        ok = probe_jpeg(f, info);
    else if (got >= 8 && memcmp(magic, "\x89PNG\r\n\x1a\n", 8) == 0)
        ok = probe_png(f, info);
    else if (got >= 2 && magic[0] == 'B' && magic[1] == 'M')
        ok = probe_bmp(f, info);
    else if (got >= 6 && (memcmp(magic, "GIF87a", 6) == 0 || memcmp(magic, "GIF89a", 6) == 0))
        ok = probe_gif(f, info);
    fclose(f);

    if (!ok || info->width <= 0 || info->height <= 0 ||
        info->width > IV_MAX_CODED_DIM || info->height > IV_MAX_CODED_DIM)
        return false;

    if (exif_swaps_axes(info->exif_orient)) {
        info->oriented_w = info->height;
        info->oriented_h = info->width;
    } else {
        info->oriented_w = info->width;
        info->oriented_h = info->height;
    }
    return true;
}

/* Streaming uncompressed 24/32-bit BMP decoder with nearest-neighbor downscale. */
static bool decode_bmp_preview(const char *path, const iv_img_info_t *info,
                               int max_dim, iv_decoded_t *out,
                               char *err, size_t err_cap)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        set_err(err, err_cap, "无法打开 BMP 文件");
        return false;
    }
    uint8_t hdr[54];
    if (fread(hdr, 1, 54, f) != 54) {
        fclose(f);
        set_err(err, err_cap, "BMP 文件头不完整");
        return false;
    }
    uint32_t data_off = read_le32(hdr + 10);
    uint32_t dib_size = read_le32(hdr + 14);
    int raw_w = read_le32s(hdr + 18);
    int raw_h_signed = read_le32s(hdr + 22);
    uint16_t bpp = read_le16(hdr + 28);
    uint32_t comp = read_le32(hdr + 30);

    if (dib_size < 40 || raw_w <= 0 || raw_h_signed == 0 ||
        (bpp != 24 && bpp != 32) || (comp != 0 && comp != 3)) {
        fclose(f);
        set_err(err, err_cap, "暂不支持此 BMP 编码");
        return false;
    }
    bool top_down = raw_h_signed < 0;
    int raw_h = abs(raw_h_signed);
    int bpp_bytes = bpp / 8;
    size_t row_stride = ((size_t)raw_w * (size_t)bpp_bytes + 3u) & ~3u;

    int dst_w = 0, dst_h = 0;
    iv_fit_dimensions(raw_w, raw_h, max_dim, &dst_w, &dst_h);
    uint16_t *pixels = malloc((size_t)dst_w * (size_t)dst_h * sizeof(uint16_t));
    uint8_t *row_buf = malloc(row_stride);
    if (!pixels || !row_buf) {
        free(pixels);
        free(row_buf);
        fclose(f);
        set_err(err, err_cap, "内存不足");
        return false;
    }

    int last_src_y = -1;
    for (int dy = 0; dy < dst_h; ++dy) {
        int oy = (int)(((int64_t)dy * raw_h) / dst_h);
        int file_y = top_down ? oy : (raw_h - 1 - oy);
        if (file_y != last_src_y) {
            long off = (long)data_off + (long)((size_t)file_y * row_stride);
            if (fseek(f, off, SEEK_SET) != 0 || fread(row_buf, 1, row_stride, f) != row_stride) {
                free(pixels);
                free(row_buf);
                fclose(f);
                set_err(err, err_cap, "BMP 数据读取失败");
                return false;
            }
            last_src_y = file_y;
        }
        uint16_t *dst = pixels + (size_t)dy * (size_t)dst_w;
        for (int dx = 0; dx < dst_w; ++dx) {
            int sx = (int)(((int64_t)dx * raw_w) / dst_w);
            const uint8_t *px = row_buf + (size_t)sx * (size_t)bpp_bytes;
            dst[dx] = iv_rgb888_to_rgb565(px[2], px[1], px[0]);
        }
    }
    free(row_buf);
    fclose(f);

    out->pixels = pixels;
    out->width = dst_w;
    out->height = dst_h;
    out->orig_w = info->oriented_w;
    out->orig_h = info->oriented_h;
    out->exif_orient = 1;
    out->scale_num = dst_w;
    out->scale_denom = raw_w;
    out->format = IV_FMT_BMP;
    out->downsampled = (dst_w < raw_w || dst_h < raw_h);
    return true;
}

#ifdef IV_HAVE_LIBJPEG
struct iv_jpeg_err {
    struct jpeg_error_mgr pub;
    jmp_buf env;
};

static void iv_jpeg_error_exit(j_common_ptr cinfo)
{
    struct iv_jpeg_err *jerr = (struct iv_jpeg_err *)cinfo->err;
    longjmp(jerr->env, 1);
}

static bool decode_jpeg_preview(const char *path, const iv_img_info_t *info,
                                int max_dim, iv_decoded_t *out,
                                char *err, size_t err_cap)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        set_err(err, err_cap, "无法打开 JPEG 文件");
        return false;
    }
    struct jpeg_decompress_struct cinfo;
    struct iv_jpeg_err jerr;
    uint16_t * volatile pixels = NULL;
    uint8_t * volatile row_buf = NULL;
    JSAMPROW row_ptr[1] = {NULL};

    cinfo.err = jpeg_std_error(&jerr.pub);
    jerr.pub.error_exit = iv_jpeg_error_exit;
    if (setjmp(jerr.env)) {
        free((void *)row_buf);
        free((void *)pixels);
        jpeg_destroy_decompress(&cinfo);
        fclose(f);
        set_err(err, err_cap, "JPEG 解码失败");
        return false;
    }

    jpeg_create_decompress(&cinfo);
    jpeg_stdio_src(&cinfo, f);
    jpeg_read_header(&cinfo, TRUE);

    int scale_num = iv_choose_jpeg_scale_num((int)cinfo.image_width,
                                             (int)cinfo.image_height, max_dim);
    cinfo.scale_num = (unsigned int)scale_num;
    cinfo.scale_denom = 8u;
    cinfo.out_color_space = JCS_RGB;
    cinfo.dct_method = JDCT_IFAST;
    jpeg_start_decompress(&cinfo);

    int dec_w = (int)cinfo.output_width;
    int dec_h = (int)cinfo.output_height;
    int orient = info->exif_orient;
    bool swap = exif_swaps_axes(orient);
    int dst_w = swap ? dec_h : dec_w;
    int dst_h = swap ? dec_w : dec_h;

    /* Clamp oversized outputs further if libjpeg still exceeded 1.35x max_dim. */
    int fit_w = dst_w, fit_h = dst_h;
    if (max_dim > 0 && (dst_w > max_dim * 4 / 3 || dst_h > max_dim * 4 / 3))
        iv_fit_dimensions(dst_w, dst_h, max_dim, &fit_w, &fit_h);

    uint16_t *local_pixels = malloc((size_t)fit_w * (size_t)fit_h * sizeof(uint16_t));
    size_t row_bytes = (size_t)dec_w * 3u;
    uint8_t *local_row = malloc(row_bytes);
    pixels = local_pixels;
    row_buf = local_row;
    row_ptr[0] = local_row;
    if (!local_pixels || !local_row) {
        free(local_row);
        free(local_pixels);
        jpeg_destroy_decompress(&cinfo);
        fclose(f);
        set_err(err, err_cap, "内存不足");
        return false;
    }

    if (fit_w == dst_w && fit_h == dst_h) {
        for (int ry = 0; ry < dec_h; ++ry) {
            jpeg_read_scanlines(&cinfo, row_ptr, 1);
            const uint8_t *src = local_row;
            if (orient == 1) {
                uint16_t *dst = local_pixels + (size_t)ry * (size_t)dst_w;
                for (int rx = 0; rx < dec_w; ++rx)
                    dst[rx] = iv_rgb888_to_rgb565(src[rx * 3], src[rx * 3 + 1], src[rx * 3 + 2]);
            } else {
                for (int rx = 0; rx < dec_w; ++rx) {
                    int ox = 0, oy = 0;
                    exif_raw_to_oriented(orient, dec_w, dec_h, rx, ry, &ox, &oy);
                    local_pixels[(size_t)oy * (size_t)dst_w + (size_t)ox] =
                        iv_rgb888_to_rgb565(src[rx * 3], src[rx * 3 + 1], src[rx * 3 + 2]);
                }
            }
        }
    } else {
        for (int ry = 0; ry < dec_h; ++ry) {
            jpeg_read_scanlines(&cinfo, row_ptr, 1);
            const uint8_t *src = local_row;
            for (int rx = 0; rx < dec_w; ++rx) {
                int ox = 0, oy = 0;
                exif_raw_to_oriented(orient, dec_w, dec_h, rx, ry, &ox, &oy);
                int fx = (int)(((int64_t)ox * fit_w) / dst_w);
                int fy = (int)(((int64_t)oy * fit_h) / dst_h);
                if (fx >= 0 && fx < fit_w && fy >= 0 && fy < fit_h)
                    local_pixels[(size_t)fy * (size_t)fit_w + (size_t)fx] =
                        iv_rgb888_to_rgb565(src[rx * 3], src[rx * 3 + 1], src[rx * 3 + 2]);
            }
        }
    }

    jpeg_finish_decompress(&cinfo);
    jpeg_destroy_decompress(&cinfo);
    free(local_row);
    fclose(f);

    out->pixels = local_pixels;
    out->width = fit_w;
    out->height = fit_h;
    out->orig_w = info->oriented_w;
    out->orig_h = info->oriented_h;
    out->exif_orient = orient;
    out->scale_num = scale_num;
    out->scale_denom = 8;
    out->format = IV_FMT_JPEG;
    out->downsampled = (fit_w < info->oriented_w || fit_h < info->oriented_h);
    return true;
}
#endif

#ifdef IV_HAVE_LIBPNG
static bool decode_png_preview(const char *path, const iv_img_info_t *info,
                               int max_dim, iv_decoded_t *out,
                               char *err, size_t err_cap)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        set_err(err, err_cap, "无法打开 PNG 文件");
        return false;
    }
    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    png_infop pinfo = png ? png_create_info_struct(png) : NULL;
    uint16_t * volatile pixels = NULL;
    uint8_t * volatile row_buf = NULL;
    uint8_t * volatile full_buf = NULL;
    if (!png || !pinfo) {
        if (png) png_destroy_read_struct(&png, &pinfo, NULL);
        fclose(f);
        set_err(err, err_cap, "PNG 初始化失败");
        return false;
    }
    if (setjmp(png_jmpbuf(png))) {
        free((void *)full_buf);
        free((void *)row_buf);
        free((void *)pixels);
        png_destroy_read_struct(&png, &pinfo, NULL);
        fclose(f);
        set_err(err, err_cap, "PNG 解码失败");
        return false;
    }

    png_init_io(png, f);
    png_read_info(png, pinfo);

    png_uint_32 raw_w = png_get_image_width(png, pinfo);
    png_uint_32 raw_h = png_get_image_height(png, pinfo);
    int color_type = png_get_color_type(png, pinfo);
    int bit_depth = png_get_bit_depth(png, pinfo);

    if (bit_depth == 16) png_set_strip_16(png);
    if (color_type == PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(png);
    if (color_type == PNG_COLOR_TYPE_GRAY && bit_depth < 8) png_set_expand_gray_1_2_4_to_8(png);
    if (png_get_valid(png, pinfo, PNG_INFO_tRNS)) png_set_tRNS_to_alpha(png);
    if (color_type == PNG_COLOR_TYPE_GRAY || color_type == PNG_COLOR_TYPE_GRAY_ALPHA)
        png_set_gray_to_rgb(png);
    if (color_type == PNG_COLOR_TYPE_RGB || color_type == PNG_COLOR_TYPE_GRAY ||
        color_type == PNG_COLOR_TYPE_PALETTE)
        png_set_filler(png, 0xff, PNG_FILLER_AFTER);

    int interlace = png_get_interlace_type(png, pinfo);
    int passes = png_set_interlace_handling(png);
    png_read_update_info(png, pinfo);

    int dst_w = 0, dst_h = 0;
    iv_fit_dimensions((int)raw_w, (int)raw_h, max_dim, &dst_w, &dst_h);
    size_t rowbytes = png_get_rowbytes(png, pinfo);
    uint16_t *local_pixels = malloc((size_t)dst_w * (size_t)dst_h * sizeof(uint16_t));
    pixels = local_pixels;
    if (!local_pixels) {
        png_destroy_read_struct(&png, &pinfo, NULL);
        fclose(f);
        set_err(err, err_cap, "内存不足");
        return false;
    }

    if (interlace == PNG_INTERLACE_NONE && passes == 1) {
        uint8_t *local_row = malloc(rowbytes);
        row_buf = local_row;
        if (!local_row) {
            free(local_pixels);
            png_destroy_read_struct(&png, &pinfo, NULL);
            fclose(f);
            set_err(err, err_cap, "内存不足");
            return false;
        }
        int next_dy = 0;
        int next_ry = 0;
        for (png_uint_32 ry = 0; ry < raw_h; ++ry) {
            png_read_row(png, local_row, NULL);
            while (next_dy < dst_h && (int)ry == next_ry) {
                uint16_t *dst = local_pixels + (size_t)next_dy * (size_t)dst_w;
                for (int dx = 0; dx < dst_w; ++dx) {
                    int sx = (int)(((int64_t)dx * (int)raw_w) / dst_w);
                    const uint8_t *px = local_row + (size_t)sx * 4u;
                    uint8_t a = px[3];
                    uint8_t r = (uint8_t)(((unsigned)px[0] * a + 0x18u * (255u - a)) / 255u);
                    uint8_t g = (uint8_t)(((unsigned)px[1] * a + 0x18u * (255u - a)) / 255u);
                    uint8_t b = (uint8_t)(((unsigned)px[2] * a + 0x18u * (255u - a)) / 255u);
                    dst[dx] = iv_rgb888_to_rgb565(r, g, b);
                }
                next_dy++;
                next_ry = next_dy < dst_h
                              ? (int)(((int64_t)next_dy * (int)raw_h) / dst_h)
                              : (int)raw_h;
            }
        }
        free(local_row);
    } else {
        /* Guard Adam7 interlaced PNGs against exhausting 64 MB RAM. */
        if ((uint64_t)rowbytes * (uint64_t)raw_h > 12u * 1024u * 1024u) {
            free(local_pixels);
            png_destroy_read_struct(&png, &pinfo, NULL);
            fclose(f);
            set_err(err, err_cap, "交错 PNG 过大");
            return false;
        }
        uint8_t *local_full = malloc(rowbytes * (size_t)raw_h);
        full_buf = local_full;
        if (!local_full) {
            free(local_pixels);
            png_destroy_read_struct(&png, &pinfo, NULL);
            fclose(f);
            set_err(err, err_cap, "内存不足");
            return false;
        }
        for (int pass = 0; pass < passes; ++pass) {
            for (png_uint_32 ry = 0; ry < raw_h; ++ry)
                png_read_row(png, local_full + (size_t)ry * rowbytes, NULL);
        }
        for (int dy = 0; dy < dst_h; ++dy) {
            int sy = (int)(((int64_t)dy * (int)raw_h) / dst_h);
            const uint8_t *src = local_full + (size_t)sy * rowbytes;
            uint16_t *dst = local_pixels + (size_t)dy * (size_t)dst_w;
            for (int dx = 0; dx < dst_w; ++dx) {
                int sx = (int)(((int64_t)dx * (int)raw_w) / dst_w);
                const uint8_t *px = src + (size_t)sx * 4u;
                uint8_t a = px[3];
                uint8_t r = (uint8_t)(((unsigned)px[0] * a + 0x18u * (255u - a)) / 255u);
                uint8_t g = (uint8_t)(((unsigned)px[1] * a + 0x18u * (255u - a)) / 255u);
                uint8_t b = (uint8_t)(((unsigned)px[2] * a + 0x18u * (255u - a)) / 255u);
                dst[dx] = iv_rgb888_to_rgb565(r, g, b);
            }
        }
        free(local_full);
    }

    png_read_end(png, NULL);
    png_destroy_read_struct(&png, &pinfo, NULL);
    fclose(f);

    out->pixels = local_pixels;
    out->width = dst_w;
    out->height = dst_h;
    out->orig_w = info->oriented_w;
    out->orig_h = info->oriented_h;
    out->exif_orient = 1;
    out->scale_num = dst_w;
    out->scale_denom = (int)raw_w;
    out->format = IV_FMT_PNG;
    out->downsampled = (dst_w < (int)raw_w || dst_h < (int)raw_h);
    return true;
}
#endif

bool iv_decode_preview_rgb565(const char *path, int max_dim,
                              iv_decoded_t *out, char *err, size_t err_cap)
{
    if (!path || !out) {
        set_err(err, err_cap, "参数无效");
        return false;
    }
    memset(out, 0, sizeof(*out));
    if (max_dim <= 0)
        max_dim = IV_PREVIEW_MAX_DIM;

    iv_img_info_t info;
    if (!iv_probe_image(path, &info)) {
        set_err(err, err_cap, "无法识别图片头或尺寸超限");
        return false;
    }

    return iv_decode_probed_rgb565(path, &info, max_dim, out, err, err_cap);
}

bool iv_decode_probed_rgb565(const char *path, const iv_img_info_t *info, int max_dim,
                             iv_decoded_t *out, char *err, size_t err_cap)
{
    if (!path || !info || !out) return false;
    memset(out, 0, sizeof(*out));
    if (max_dim <= 0) max_dim = IV_PREVIEW_MAX_DIM;
    switch (info->format) {
    case IV_FMT_BMP:
        return decode_bmp_preview(path, info, max_dim, out, err, err_cap);
#ifdef IV_HAVE_LIBJPEG
    case IV_FMT_JPEG:
        return decode_jpeg_preview(path, info, max_dim, out, err, err_cap);
#endif
#ifdef IV_HAVE_LIBPNG
    case IV_FMT_PNG:
        return decode_png_preview(path, info, max_dim, out, err, err_cap);
#endif
    default:
        /* A known but uncompiled format can use the LVGL decoder. */
        if (err && err_cap) err[0] = 0;
        return false;
    }
}
