#include "draw_recorder.h"

#include "core/math.h"
#include "render/backend/unit_quad.h"

#include <algorithm>
#include <cstring>

namespace creact {
    namespace {
        constexpr uint32_t kInstanceAlignment = 16;

        struct DekoGlobals {
            float viewportW;
            float viewportH;
            float originX;
            float originY;
        };

        template<typename Instance>
        uint32_t byteSize(const std::vector<Instance> &instances) {
            return static_cast<uint32_t>(instances.size() * sizeof(Instance));
        }

        uint32_t uniformSize(size_t bytes) {
            return dekoAlignUp(static_cast<uint32_t>(bytes), DK_UNIFORM_BUF_ALIGNMENT);
        }

        DkBlendFactor dekoBlendFactor(BlendFactor factor) {
            switch (factor) {
                case BlendFactor::One: return DkBlendFactor_One;
                case BlendFactor::OneMinusSrcColor: return DkBlendFactor_InvSrcColor;
                case BlendFactor::DstColor: return DkBlendFactor_DstColor;
                case BlendFactor::OneMinusSrcAlpha: break;
            }

            return DkBlendFactor_InvSrcAlpha;
        }

        LayerRect rootRect(const DekoFrame &frame) {
            return fullLayerRect(LayerSpace{frame.scale.x, frame.scale.y, frame.framebufferW, frame.framebufferH});
        }
    }

    EffectTarget DekoSurface::effectTarget() const {
        return EffectTarget{rect.x, rect.y, target ? target->width : rect.w, target ? target->height : rect.h};
    }

    DekoDrawRecorder::DekoDrawRecorder(DekoDevice &device, DekoLinearAllocator &scratch, const DekoPipelines &pipelines,
                                       DekoTextureCache &textures, DekoRenderTargets &targets, const DrawList &list)
        : device_(device),
          scratch_(scratch),
          pipelines_(pipelines),
          textures_(textures),
          targets_(targets),
          list_(list),
          scissors_(0, 0, ScissorScale{}),
          clips_(list.clipShapes()),
          layers_(DekoSurface{}) {
    }

    bool DekoDrawRecorder::copyToScratch(const void *data, uint32_t bytes, uint32_t alignment, DkGpuAddr *gpu) {
        if (bytes == 0) return true;

        void *cpu = nullptr;
        if (!scratch_.allocate(bytes, alignment, &cpu, gpu)) return false;

        std::memcpy(cpu, data, bytes);

        return true;
    }

    DkGpuAddr DekoDrawRecorder::uniforms(const void *data, uint32_t bytes) {
        DkGpuAddr gpu = 0;
        void *cpu = nullptr;
        const uint32_t size = uniformSize(bytes);
        if (!scratch_.allocate(size, DK_UNIFORM_BUF_ALIGNMENT, &cpu, &gpu)) return 0;

        std::memset(cpu, 0, size);
        std::memcpy(cpu, data, bytes);

        return gpu;
    }

    bool DekoDrawRecorder::upload() {
        const GradientUniforms noGradient{};
        buffers_.noGradient = uniforms(&noGradient, sizeof(noGradient));
        buffers_.noClip = uniforms(&ClipShapeStack::none(), sizeof(ClipUniforms));

        return buffers_.noGradient && buffers_.noClip &&
               copyToScratch(kUnitQuadVertices, sizeof(kUnitQuadVertices), kInstanceAlignment,
                             &buffers_.quadVertices) &&
               copyToScratch(kUnitQuadIndices, sizeof(kUnitQuadIndices), kInstanceAlignment, &buffers_.quadIndices) &&
               copyToScratch(list_.boxes().data(), byteSize(list_.boxes()), kInstanceAlignment, &buffers_.boxes) &&
               copyToScratch(list_.texts().data(), byteSize(list_.texts()), kInstanceAlignment, &buffers_.texts) &&
               copyToScratch(list_.images().data(), byteSize(list_.images()), kInstanceAlignment, &buffers_.images);
    }

    void DekoDrawRecorder::beginFrame(const DekoFrame &frame) {
        frame_ = frame;
        buffers_ = Buffers{};
        dpiScale_ = ratioOrOne(float(frame.framebufferW), frame.logicalW);
        scissors_.reset(frame.framebufferW, frame.framebufferH, frame.scale);
        clips_.reset();
        layers_.reset(DekoSurface{nullptr, frame.target, rootRect(frame)});
        boundHeight_ = frame.framebufferH;
        clipUniforms_ = 0;
        blend_ = BlendMode::Normal;
        blending_ = true;
    }

    void DekoDrawRecorder::record(const DekoFrame &frame) {
        if (list_.commands().empty() || !frame.target) return;

        beginFrame(frame);
        if (!upload()) return;

        dk::CmdBuf cmdbuf = device_.cmdbuf;
        cmdbuf.bindIdxBuffer(DkIdxFormat_Uint16, buffers_.quadIndices);
        cmdbuf.bindUniformBuffer(DkStage_Fragment, 1, buffers_.noGradient, uniformSize(sizeof(GradientUniforms)));
        useSurface(layers_.current());
        clipUniforms_ = buffers_.noClip;
        restoreClip();
        applyScissor();
        const std::span<const DrawCmd> cmds = list_.commands();
        for (size_t i = 0; i < cmds.size();) {
            const DrawKind kind = cmds[i].kind;
            if (kind == DrawKind::TextShadow || kind == DrawKind::ImageShadow) {
                i = drawShadowBatch(i);
                continue;
            }

            drawCommand(cmds[i]);
            ++i;
        }

        bindBlend(BlendMode::Normal);
        setBlending(true);
    }

    void DekoDrawRecorder::bindGlobals(float originX, float originY, float spanW, float spanH) {
        const DekoGlobals globals{spanW, spanH, originX, originY};
        const DkGpuAddr gpu = uniforms(&globals, sizeof(globals));
        if (!gpu) return;

        device_.cmdbuf.bindUniformBuffer(DkStage_Vertex, 0, gpu, uniformSize(sizeof(DekoGlobals)));
    }

    void DekoDrawRecorder::sync() {
        device_.cmdbuf.barrier(DkBarrier_Fragments, DkInvalidateFlags_Image);
    }

    void DekoDrawRecorder::bindSurface(const DekoSurface &surface) {
        dk::CmdBuf cmdbuf = device_.cmdbuf;
        const EffectTarget space = surface.effectTarget();
        sync();
        if (surface.target) {
            dk::ImageView view{surface.target->image};
            cmdbuf.bindRenderTargets(&view);
        } else {
            cmdbuf.bindRenderTargets(surface.view);
        }

        cmdbuf.setViewports(0, {DkViewport{0.0f, 0.0f, float(space.width), float(space.height), 0.0f, 1.0f}});
        boundHeight_ = space.height;
        useSurface(surface);
    }

    void DekoDrawRecorder::useSurface(const DekoSurface &surface) {
        const EffectTarget space = surface.effectTarget();
        const float sx = positiveOrOne(frame_.scale.x);
        const float sy = positiveOrOne(frame_.scale.y);
        bindGlobals(float(space.x) / sx, float(space.y) / sy, float(space.width) / sx, float(space.height) / sy);
        surface_ = surface;
    }

    void DekoDrawRecorder::bindTarget(DekoTarget *target) {
        dk::CmdBuf cmdbuf = device_.cmdbuf;
        sync();
        dk::ImageView view{target->image};
        cmdbuf.bindRenderTargets(&view);
        cmdbuf.setViewports(0, {DkViewport{0.0f, 0.0f, float(target->width), float(target->height), 0.0f, 1.0f}});
        boundHeight_ = target->height;
    }

    ScissorRect DekoDrawRecorder::visibleScissor() const {
        const LayerRect &r = surface_.rect;

        return intersect(scissors_.top(), ScissorRect{r.x, r.y, r.w, r.h});
    }

    void DekoDrawRecorder::setScissor(const ScissorRect &local) {
        const int x0 = std::max(local.x, 0);
        const int y0 = std::max(local.y, 0);
        const int x1 = std::max(local.x + local.w, x0);
        const int y1 = std::max(local.y + local.h, y0);
        const int top = frame_.bottomUp ? std::max(boundHeight_ - y1, 0) : y0;
        const int bottom = frame_.bottomUp ? std::max(boundHeight_ - y0, top) : y1;
        device_.cmdbuf.setScissors(0, {DkScissor{
                                          static_cast<uint32_t>(x0), static_cast<uint32_t>(top),
                                          static_cast<uint32_t>(x1 - x0), static_cast<uint32_t>(bottom - top)
                                      }});
    }

    void DekoDrawRecorder::applyScissor() {
        setScissor(localRegion(visibleScissor(), surface_.effectTarget()));
    }

    void DekoDrawRecorder::bindBlend(BlendMode mode) {
        if (mode == blend_) return;

        const BlendEquation eq = blendEquation(mode);
        dk::BlendState blend;
        blend.setFactors(dekoBlendFactor(eq.srcColor), dekoBlendFactor(eq.dstColor), dekoBlendFactor(eq.srcAlpha),
                         dekoBlendFactor(eq.dstAlpha));
        blend.setOps(DkBlendOp_Add, DkBlendOp_Add);
        device_.cmdbuf.bindBlendStates(0, {blend});
        blend_ = mode;
    }

    void DekoDrawRecorder::setBlending(bool enabled) {
        if (enabled == blending_) return;

        dk::ColorState color;
        color.setBlendEnable(0, enabled);
        device_.cmdbuf.bindColorState(color);
        blending_ = enabled;
    }

    void DekoDrawRecorder::bindClip(const ClipUniforms &u) {
        const DkGpuAddr gpu = uniforms(&u, sizeof(u));
        if (!gpu) return;

        clipUniforms_ = gpu;
        restoreClip();
    }

    void DekoDrawRecorder::bindNoClip() {
        device_.cmdbuf.bindUniformBuffer(DkStage_Fragment, 0, buffers_.noClip, uniformSize(sizeof(ClipUniforms)));
    }

    void DekoDrawRecorder::restoreClip() {
        if (!clipUniforms_) return;

        device_.cmdbuf.bindUniformBuffer(DkStage_Fragment, 0, clipUniforms_, uniformSize(sizeof(ClipUniforms)));
    }

    void DekoDrawRecorder::drawCommand(const DrawCmd &cmd) {
        switch (cmd.kind) {
            case DrawKind::Box: drawBoxes(cmd); break;
            case DrawKind::Text: drawTexts(cmd); break;
            case DrawKind::Image: drawImages(cmd); break;
            case DrawKind::TextShadow:
            case DrawKind::ImageShadow: break;
            case DrawKind::BeginClip:
                scissors_.push(cmd.clip);
                clips_.push(cmd.shape);
                applyScissor();
                if (clips_.takeChanged()) bindClip(clips_.uniforms());
                break;
            case DrawKind::EndClip:
                scissors_.pop();
                clips_.pop();
                applyScissor();
                if (clips_.takeChanged()) bindClip(clips_.uniforms());
                break;
            case DrawKind::BeginLayer: beginLayer(cmd); break;
            case DrawKind::EndLayer: endLayer(cmd); break;
            case DrawKind::Backdrop: drawBackdrop(cmd); break;
        }
    }

    void DekoDrawRecorder::drawBoxes(const DrawCmd &cmd) {
        const GradientUniforms *gradient = entryAt(list_.gradients(), cmd.gradient);
        const uint32_t size = uniformSize(sizeof(GradientUniforms));
        const DkGpuAddr table = gradient ? uniforms(gradient, sizeof(*gradient)) : 0;
        if (table) device_.cmdbuf.bindUniformBuffer(DkStage_Fragment, 1, table, size);

        drawInstances(DekoPipelineKind::Box, buffers_.boxes, cmd, list_.boxes().size(), {});
        if (table) device_.cmdbuf.bindUniformBuffer(DkStage_Fragment, 1, buffers_.noGradient, size);
    }

    void DekoDrawRecorder::drawTexts(const DrawCmd &cmd) {
        if (!frame_.atlasReady) return;

        const uint32_t color = frame_.colorAtlasReady ? kDekoColorAtlasDescriptorId : kDekoAtlasDescriptorId;
        const uint32_t atlases[] = {kDekoAtlasDescriptorId, color};
        drawInstances(DekoPipelineKind::Text, buffers_.texts, cmd, list_.texts().size(), atlases);
    }

    void DekoDrawRecorder::drawImages(const DrawCmd &cmd) {
        const DekoTexture *texture = textures_.resolve(cmd.texture);
        if (!texture) return;

        bindBlend(cmd.blend);
        drawInstances(DekoPipelineKind::Image, buffers_.images, cmd, list_.images().size(),
                      std::span(&texture->descriptorId, 1));
        bindBlend(BlendMode::Normal);
    }

    void DekoDrawRecorder::drawInstances(DekoPipelineKind kind, DkGpuAddr instances, const DrawCmd &cmd, size_t total,
                                         std::span<const uint32_t> textureIds) {
        if (!cmd.instanceCount || !instances || cmd.instanceFirst + cmd.instanceCount > total) return;

        dk::CmdBuf cmdbuf = device_.cmdbuf;
        const uint32_t stride = DekoPipelines::instanceStride(kind);
        pipelines_.bind(cmdbuf, kind);
        for (uint32_t binding = 0; binding < textureIds.size(); ++binding) {
            cmdbuf.bindTextures(DkStage_Fragment, binding, dkMakeTextureHandle(textureIds[binding], kDekoSamplerId));
        }

        cmdbuf.bindVtxBuffer(0, buffers_.quadVertices, sizeof(kUnitQuadVertices));
        cmdbuf.bindVtxBuffer(1, instances + static_cast<DkGpuAddr>(cmd.instanceFirst) * stride,
                             static_cast<uint32_t>(cmd.instanceCount) * stride);
        cmdbuf.drawIndexed(DkPrimitive_Triangles, kUnitQuadIndexCount, static_cast<uint32_t>(cmd.instanceCount), 0, 0,
                           0);
    }

    DekoTarget *DekoDrawRecorder::beginTarget(DekoTargetFormat format, int width, int height) {
        DekoTarget *target = targets_.acquire(format, width, height);
        if (!target) return nullptr;

        bindTarget(target);
        setScissor(ScissorRect{0, 0, width, height});
        device_.cmdbuf.clearColor(0, DkColorMask_RGBA, 0.0f, 0.0f, 0.0f, 0.0f);

        return target;
    }

    void DekoDrawRecorder::releaseTarget(DekoTarget *target, DekoTargetFormat format) {
        targets_.release(format, target);
    }

    void DekoDrawRecorder::beginLayer(const DrawCmd &cmd) {
        const LayerRect *rect = entryAt(list_.layerRects(), cmd.layer);
        DekoTarget *target = rect && !rect->empty() ? beginTarget(DekoTargetFormat::Color, rect->targetW, rect->targetH)
                                                    : nullptr;
        const DekoSurface layer = target ? DekoSurface{target, nullptr, *rect} : DekoSurface{};
        layers_.push(layer, cmd.clip);
        if (!target) return;

        scissors_.pushBound(effectRegion(cmd.clip, effectFrame()));
        useSurface(layer);
        applyScissor();
    }

    void DekoDrawRecorder::endLayer(const DrawCmd &cmd) {
        const auto closed = layers_.pop();
        if (!closed || !closed->target) return;

        scissors_.popBound();
        bindSurface(layers_.current());
        if (cmd.effect < 0 || !endLayerWithEffect(cmd, closed->target, closed->bounds)) {
            compositeLayer(cmd, closed->target);
        }

        applyScissor();
        releaseTarget(closed->target.target);
    }

    void DekoDrawRecorder::compositeLayer(const DrawCmd &cmd, const DekoSurface &layer) {
        applyScissor();
        bindNoClip();
        drawInstances(DekoPipelineKind::Image, buffers_.images, cmd, list_.images().size(),
                      std::span(&layer.target->descriptorId, 1));
        restoreClip();
    }
}
