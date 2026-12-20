#pragma once

#include <srgnvdec/stream.h>

struct vp_buffers {
    unsigned capture, pp, smooth, output_size;
    uint64_t dma_bytes;
};

int vp_plan_buffers(const struct srgnvdec_stream_info *info, bool rotate,
                    unsigned smooth, uint64_t available, bool streaming,
                    struct vp_buffers *plan);
