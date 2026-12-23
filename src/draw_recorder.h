#ifndef CREACT_NX_DRAW_RECORDER_H
#define CREACT_NX_DRAW_RECORDER_H

#include "render/backend/clip_shape_stack.h"
#include "device.h"
#include "pipeline.h"
#include "render_targets.h"
#include "texture_cache.h"
#include "render/backend/draw/draw_list.h"
#include "render/backend/effect_uniforms.h"
#include "render/backend/layer_stack.h"
#include "render/backend/scissor_stack.h"
#include "render/backend/shadow_geometry.h"

#include <span>

namespace creact {
    struct DekoFrame {
        const DkImageView *target = nullptr;
        int framebufferW = 0;
        int framebufferH = 0;
        float logicalW = 0.0f;
        float logicalH = 0.0f;
        ScissorScale scale;
        bool atlasReady = false;
        bool colorAtlasReady = false;
        bool bottomUp = false;
    };

    struct DekoSurface {
        DekoTarget *target = nullptr;
        const DkImageView *view = nullptr;
        LayerRect rect;

        explicit operator bool() const { return target || view; }

        EffectTarget effectTarget() const;
    };

    class DekoDrawRecorder {
    public:
        DekoDrawRecorder(DekoDevice &device, DekoLinearAllocator &scratch, const DekoPipelines &pipelines,
                         DekoTextureCache &textures, DekoRenderTargets &targets, const DrawList &list);

        void record(const DekoFrame &frame);

    private:
        struct Buffers {
            DkGpuAddr quadVertices = 0;
            DkGpuAddr quadIndices = 0;
            DkGpuAddr boxes = 0;
            DkGpuAddr texts = 0;
            DkGpuAddr images = 0;
            DkGpuAddr noGradient = 0;
            DkGpuAddr noClip = 0;
        };

        struct ShadowBatch {
            DrawKind kind;
            size_t first;
            size_t end;
            float blurPx;
            void *texture;
        };

        struct BlurArea {
            ScissorRect region;
            ScissorRect draw;
        };

        bool upload();

        void beginFrame(const DekoFrame &frame);

        bool copyToScratch(const void *data, uint32_t bytes, uint32_t alignment, DkGpuAddr *gpu);

        DkGpuAddr uniforms(const void *data, uint32_t bytes);

        void sync();

        void bindSurface(const DekoSurface &surface);

        void useSurface(const DekoSurface &surface);

        void bindTarget(DekoTarget *target);

        void bindGlobals(float originX, float originY, float spanW, float spanH);

        void setScissor(const ScissorRect &local);

        void applyScissor();

        ScissorRect visibleScissor() const;

        void bindClip(const ClipUniforms &uniforms);

        void bindNoClip();

        void restoreClip();

        void bindBlend(BlendMode mode);

        void setBlending(bool enabled);

        void drawCommand(const DrawCmd &cmd);

        void drawBoxes(const DrawCmd &cmd);

        void drawTexts(const DrawCmd &cmd);

        void drawImages(const DrawCmd &cmd);

        void drawInstances(DekoPipelineKind kind, DkGpuAddr instances, const DrawCmd &cmd, size_t total,
                           std::span<const uint32_t> textureIds);

        void beginLayer(const DrawCmd &cmd);

        void endLayer(const DrawCmd &cmd);

        void compositeLayer(const DrawCmd &cmd, const DekoSurface &layer);

        DekoTarget *beginTarget(DekoTargetFormat format, int width, int height);

        void clearTargetRegion(DekoTarget *target, const ScissorRect &clear);

        void releaseTarget(DekoTarget *target, DekoTargetFormat format = DekoTargetFormat::Color);

        EffectFrame effectFrame() const;

        bool endLayerWithEffect(const DrawCmd &cmd, const DekoSurface &layer, const ClipRect &bounds);

        void drawLayerShadow(const LayerEffect &effect, const DekoSurface &layer, const BlurArea &area);

        DekoTarget *backdropForBlend(const DekoSurface &parent, const EffectTarget &space, const ScissorRect &draw);

        void drawBackdrop(const DrawCmd &cmd);

        DekoTarget *copyForBackdrop(const DekoSurface &source, const ScissorRect &needed, const ScissorRect &region,
                                    EffectTarget &space);

        void blitInto(DekoTarget *into, const ScissorRect &dst, uint32_t source, const ScissorRect &src, int srcW,
                      int srcH);

        DekoTarget *blurTarget(const EffectFrame &local, DekoTarget *source, const BlurArea &area, float sigma);

        DekoTarget *blurAtFullSize(const EffectFrame &local, DekoTarget *source, const BlurArea &area, float sigma);

        DekoTarget *blurDownsampled(const EffectFrame &local, DekoTarget *source, const BlurArea &area, float sigma,
                                    int levels);

        void blurPasses(const EffectFrame &local, DekoTarget *source, DekoTarget *via, DekoTarget *into,
                        const BlurArea &area, float sigma);

        void effectPass(const ScissorRect &scissor, const EffectUniforms &u, uint32_t source, uint32_t backdrop);

        void compositeEffect(const DekoSurface &into, const ScissorRect &draw, const EffectUniforms &u, uint32_t source,
                             uint32_t backdrop, bool opaque, BlendMode fixedBlend);

        ShadowBatch shadowBatchAt(size_t index) const;

        size_t drawShadowBatch(size_t index);

        bool shadowBounds(const ShadowBatch &batch, BlurBox &box) const;

        void renderShadowSilhouettes(const ShadowBatch &batch, DekoTarget *into, const ScissorRect &scissor,
                                     const ScissorRect &clear);

        DekoTarget *blurSilhouettes(float blurPx, BlurBox &box, DekoTarget *a, DekoTarget *b, const ScissorRect &clear);

        void compositeShadow(DekoTarget *blurred, const BlurBox &box);

        Size2 shadowTargetSize() const;

        DekoDevice &device_;
        DekoLinearAllocator &scratch_;
        const DekoPipelines &pipelines_;
        DekoTextureCache &textures_;
        DekoRenderTargets &targets_;
        const DrawList &list_;
        DekoFrame frame_;
        Buffers buffers_;
        ScissorStack scissors_;
        ClipShapeStack clips_;
        LayerStack<DekoSurface> layers_;
        DekoSurface surface_;
        DkGpuAddr clipUniforms_ = 0;
        BlendMode blend_ = BlendMode::Normal;
        bool blending_ = true;
        float dpiScale_ = 1.0f;
        int boundHeight_ = 0;
    };
}

#endif
