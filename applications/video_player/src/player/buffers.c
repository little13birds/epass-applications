#include "player/buffers.h"
#include "config.h"

#include <errno.h>

int vp_plan_buffers(const struct srgnvdec_stream_info *info, bool rotate,
                    unsigned smooth, uint64_t available, bool streaming,
                    struct vp_buffers *plan)
{
    unsigned limit = (uint64_t)info->coded_width * info->coded_height >=
                     VDEC_CAPTURE_LARGE_AREA ? VDEC_CAPTURE_BUF_MAX_LARGE :
                                               VDEC_CAPTURE_BUF_MAX_SMALL;
    unsigned base = info->capture_buffers < limit ? info->capture_buffers : limit;
    unsigned floor = info->capture_floor;
    unsigned size = info->codec == SRGNVDEC_STREAM_CODEC_H265 ?
                    VDEC_OUTPUT_BUF_SIZE_H265 : VDEC_OUTPUT_BUF_SIZE;
    if (info->max_au_size > size)
        return -EFBIG;
    if (!floor || floor >= VDEC_PP_MAX_FRAMES || !smooth || smooth > MP_SMOOTH_BUFS_MAX)
        return -EINVAL;
    if (base < floor)
        base = floor;
    if (smooth > VDEC_PP_MAX_FRAMES - base)
        smooth = VDEC_PP_MAX_FRAMES - base;

#if EPASS_PLATFORM_F1C
    (void)available;
    (void)streaming;
#else
    // 音频、界面和内核还会分配内存。渐进播放的 memfd 预读窗口也可能尚未填满。
    uint64_t reserve = (streaming ? 7u : 4u) * 1024 * 1024;
    if (rotate)
        smooth = 1;
    if (info->codec == SRGNVDEC_STREAM_CODEC_H265) {
        unsigned quantum = 64u * 1024;
        unsigned needed = (info->max_au_size + 2 * quantum - 1) / quantum * quantum;
        if (needed < size)
            size = needed;
    }
#endif
    for (;;) {
        unsigned capture = base + smooth;
        unsigned pp = 0;
        if (rotate) {
            // D1s 阻塞翻页后才归还旧帧。队列里的下一帧就是双缓冲的写入端。
            pp = MP_PP_HOLD;
#if EPASS_PLATFORM_F1C
            pp += smooth;
#endif
            capture = base > floor + MP_PP_HOLD ? base - MP_PP_HOLD : floor;
        }
        *plan = (struct vp_buffers){capture, pp, smooth, size, 0};
#if EPASS_PLATFORM_F1C
        return 0;
#else
        if (srgnvdec_d1s_estimate_dma_bytes(info, capture, VDEC_OUTPUT_BUF_COUNT,
                                            size, pp, &plan->dma_bytes) < 0)
            return -EINVAL;
        if (available >= reserve && plan->dma_bytes <= available - reserve)
            return 0;
        // pacer 的队列必须非空。
        if (smooth > 1)
            --smooth;
        else if (base > floor)
            --base;
        else
            return -ENOMEM;
#endif
    }
}
