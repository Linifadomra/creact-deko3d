#ifndef CREACT_NX_DRAW_RECORDER_H
#define CREACT_NX_DRAW_RECORDER_H

#include "render/backend/clip_shape_stack.h"
#include "device.h"
#include "pipeline.h"
#include "texture_cache.h"
#include "render/backend/draw/draw_list.h"
#include "render/backend/scissor_stack.h"

#include <vector>

namespace creact {
    struct DekoFrame {
        int framebufferW = 0;
        int framebufferH = 0;
        float logicalW = 0.0f;
        float logicalH = 0.0f;
        ScissorScale scale;
        bool atlasReady = false;
    };

    class DekoDrawRecorder {
    public:
        DekoDrawRecorder(DekoDevice &device, DekoLinearAllocator &scratch, const DekoPipelines &pipelines,
                         DekoTextureCache &textures, const DrawList &list, const std::vector<TextInstance> &texts);

        void record(const DekoFrame &frame);

    private:
        struct Buffers {
            DkGpuAddr quadVertices = 0;
            DkGpuAddr quadIndices = 0;
            DkGpuAddr globals = 0;
            uint32_t globalsSize = 0;
            DkGpuAddr boxes = 0;
            DkGpuAddr texts = 0;
            DkGpuAddr images = 0;
        };

        bool upload(const DekoFrame &frame);

        bool copyToScratch(const void *data, uint32_t bytes, uint32_t alignment, DkGpuAddr *gpu);

        void setScissor(const ScissorRect &rect);

        void bindClip(const ClipUniforms &uniforms);

        void bindBlend(BlendMode mode);

        void drawCommand(const DrawCmd &cmd, const DekoFrame &frame, ScissorStack &scissors);

        void drawInstances(DekoPipelineKind kind, DkGpuAddr instances, const DrawCmd &cmd, size_t total,
                           uint32_t textureId);

        DekoDevice &device_;
        DekoLinearAllocator &scratch_;
        const DekoPipelines &pipelines_;
        DekoTextureCache &textures_;
        const DrawList &list_;
        const std::vector<TextInstance> &texts_;
        Buffers buffers_;
        ClipShapeStack clips_;
        BlendMode blend_ = BlendMode::Normal;
    };
}

#endif
