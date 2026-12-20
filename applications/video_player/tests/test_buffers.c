#include "player/buffers.h"
#include "config.h"

#include <assert.h>
#include <errno.h>

int main(void)
{
    const uint64_t mib = 1024 * 1024;
    struct srgnvdec_stream_info info = {
        .codec = SRGNVDEC_STREAM_CODEC_H264,
        .coded_width = 1920, .coded_height = 1088,
        .capture_floor = 7, .capture_buffers = 8,
        .mv_bytes_per_capture = 120 * 68 * 32, .max_au_size = 100000
    };
    struct vp_buffers plan;
    uint64_t minimum;
    assert(srgnvdec_d1s_estimate_dma_bytes(&info, 7, 2, VDEC_OUTPUT_BUF_SIZE,
                                           2, &minimum) == 0);
    uint64_t available = minimum + 4 * mib;
    assert(vp_plan_buffers(&info, true, 8, available, false, &plan) == 0);
    assert(plan.capture == 7 && plan.pp == 2 && plan.smooth == 1);
    assert(plan.dma_bytes == minimum);
    assert(vp_plan_buffers(&info, true, 8, available - 1, false, &plan) == -ENOMEM);
    assert(vp_plan_buffers(&info, false, 8, available - 1, false, &plan) == 0);
    assert(plan.capture >= info.capture_floor && !plan.pp && plan.smooth);
    assert(vp_plan_buffers(&info, true, 8, available, true, &plan) == -ENOMEM);
    assert(vp_plan_buffers(&info, true, 8, available + 3 * mib, true, &plan) == 0);
    assert(vp_plan_buffers(&info, false, 8, 0, false, &plan) == -ENOMEM);

    info.capture_floor = 14;
    assert(vp_plan_buffers(&info, false, 8, 40 * mib, false, &plan) == -ENOMEM);
    assert(plan.capture >= 14);
    info.coded_width = 640;
    info.coded_height = 352;
    info.capture_floor = 5;
    info.codec = SRGNVDEC_STREAM_CODEC_H265;
    info.mv_bytes_per_capture = 32768;
    assert(vp_plan_buffers(&info, true, 8, 30 * mib, false, &plan) == 0);
    assert(plan.smooth == 1 && plan.pp == 2 && plan.output_size == 192 * 1024);
    info.max_au_size = VDEC_OUTPUT_BUF_SIZE_H265;
    assert(vp_plan_buffers(&info, false, 8, 30 * mib, false, &plan) == 0);
    assert(plan.output_size == VDEC_OUTPUT_BUF_SIZE_H265 && plan.smooth == 8);
    ++info.max_au_size;
    assert(vp_plan_buffers(&info, false, 8, 30 * mib, false, &plan) == -EFBIG);
    return 0;
}
