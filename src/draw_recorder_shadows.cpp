#include "draw_recorder.h"

#include "core/math.h"
#include "render/backend/draw/instance_bounds.h"

#include <algorithm>

namespace creact {
    namespace {
        struct BlurUniforms {
            float texel[2];
            float dir[2];
            float stepPx;
            float pad[3];
        };

        struct BlitRect {
            float rect[4];
        };

        template<typename Instance>
        bool unionOfInstances(std::span<const DrawCmd> cmds, size_t first, size_t end,
                              const std::vector<Instance> &instances, BlurBox &box) {
            bool any = false;
            for (size_t c = first; c < end; ++c) {
                const size_t last = std::min(cmds[c].instanceFirst + cmds[c].instanceCount, instances.size());
                for (size_t i = cmds[c].instanceFirst; i < last; ++i) {
                    const Instance &inst = instances[i];
                    const AffineBounds b = transformedBounds(instanceTransform(inst), inst.x, inst.y, inst.w, inst.h);
                    growToInclude(box, any, b.x0, b.y0, b.x1 - b.x0, b.y1 - b.y0);
                }
            }

            return any;
        }

        bool sameBatch(const DrawCmd &a, const DrawCmd &b, float scale) {
            return a.kind == b.kind && a.shadowBlur * scale == b.shadowBlur * scale && a.texture == b.texture;
        }
    }

    Size2 DekoDrawRecorder::shadowTargetSize() const {
        return Size2{float(shadowTargetExtent(frame_.framebufferW)), float(shadowTargetExtent(frame_.framebufferH))};
    }

    DekoDrawRecorder::ShadowBatch DekoDrawRecorder::shadowBatchAt(size_t index) const {
        const std::span<const DrawCmd> cmds = list_.commands();
        size_t end = index + 1;
        while (end < cmds.size() && sameBatch(cmds[index], cmds[end], dpiScale_)) ++end;

        return ShadowBatch{cmds[index].kind, index, end, cmds[index].shadowBlur * dpiScale_, cmds[index].texture};
    }

    size_t DekoDrawRecorder::drawShadowBatch(size_t index) {
        const ShadowBatch batch = shadowBatchAt(index);
        if (!pipelines_.shadowsReady()) return batch.end;

        BlurBox box;
        if (!shadowBounds(batch, box)) return batch.end;

        const Size2 size = shadowTargetSize();
        const ScissorRect seed = renderTargetScissor(box, size);
        if (seed.empty()) return batch.end;

        const BlurSchedule schedule = blurSchedule(batch.blurPx);
        const float reach = schedule.reach * float(schedule.iterations);
        const ScissorRect clear = renderTargetScissor(
            BlurBox{box.x0 - 2.0f * reach, box.y0 - 2.0f * reach, box.x1 + 2.0f * reach, box.y1 + 2.0f * reach}, size);
        const int w = static_cast<int>(size.w);
        const int h = static_cast<int>(size.h);
        DekoTarget *a = targets_.acquire(DekoTargetFormat::Shadow, w, h);
        DekoTarget *b = a ? targets_.acquire(DekoTargetFormat::Shadow, w, h) : nullptr;
        if (b) {
            renderShadowSilhouettes(batch, a, seed, clear);
            if (DekoTarget *blurred = blurSilhouettes(batch.blurPx, box, a, b, clear)) compositeShadow(blurred, box);
        }

        releaseTarget(a, DekoTargetFormat::Shadow);
        releaseTarget(b, DekoTargetFormat::Shadow);
        bindSurface(surface_);
        applyScissor();

        return batch.end;
    }

    bool DekoDrawRecorder::shadowBounds(const ShadowBatch &batch, BlurBox &box) const {
        const std::span<const DrawCmd> cmds = list_.commands();
        const bool any = batch.kind == DrawKind::TextShadow
                             ? unionOfInstances(cmds, batch.first, batch.end, list_.texts(), box)
                             : unionOfInstances(cmds, batch.first, batch.end, list_.images(), box);
        if (!any) return false;

        box = toRenderTarget(box, Size2{frame_.logicalW, frame_.logicalH}, shadowTargetSize());

        return true;
    }

    void DekoDrawRecorder::clearTargetRegion(DekoTarget *target, const ScissorRect &clear) {
        bindTarget(target);
        setScissor(clear);
        device_.cmdbuf.clearColor(0, DkColorMask_RGBA, 0.0f, 0.0f, 0.0f, 0.0f);
    }

    void DekoDrawRecorder::renderShadowSilhouettes(const ShadowBatch &batch, DekoTarget *into,
                                                   const ScissorRect &scissor, const ScissorRect &clear) {
        const bool text = batch.kind == DrawKind::TextShadow;
        const DekoTexture *texture = text ? nullptr : textures_.resolve(batch.texture);
        if ((text && !frame_.atlasReady) || (!text && !texture)) return;

        clearTargetRegion(into, clear);
        setScissor(scissor);
        bindGlobals(0.0f, 0.0f, frame_.logicalW, frame_.logicalH);
        bindNoClip();
        const std::span<const DrawCmd> cmds = list_.commands();
        for (size_t c = batch.first; c < batch.end; ++c) {
            if (text) {
                drawTexts(cmds[c]);
            } else {
                drawInstances(DekoPipelineKind::Image, buffers_.images, cmds[c], list_.images().size(),
                              std::span(&texture->descriptorId, 1));
            }
        }

        restoreClip();
    }

    DekoTarget *DekoDrawRecorder::blurSilhouettes(float blurPx, BlurBox &box, DekoTarget *a, DekoTarget *b,
                                                  const ScissorRect &clear) {
        const Size2 size = shadowTargetSize();
        DekoTarget *targets[2] = {a, b};
        const BlurSchedule schedule = blurSchedule(blurPx);
        dk::CmdBuf cmdbuf = device_.cmdbuf;
        int src = 0;
        setBlending(false);
        for (int iteration = 0; iteration < schedule.iterations * 2; ++iteration) {
            const bool horizontal = iteration % 2 == 0;
            if (horizontal) {
                box.x0 -= schedule.reach;
                box.x1 += schedule.reach;
            } else {
                box.y0 -= schedule.reach;
                box.y1 += schedule.reach;
            }

            const BlurUniforms u{
                {1.0f / std::max(size.w, 1.0f), 1.0f / std::max(size.h, 1.0f)},
                {horizontal ? 1.0f : 0.0f, horizontal ? 0.0f : 1.0f},
                schedule.stepPx,
                {}
            };
            const DkGpuAddr gpu = uniforms(&u, sizeof(u));
            if (!gpu) break;

            DekoTarget *into = targets[1 - src];
            clearTargetRegion(into, clear);
            setScissor(renderTargetScissor(box, size));
            pipelines_.bind(cmdbuf, DekoPipelineKind::Blur);
            cmdbuf.bindUniformBuffer(DkStage_Fragment, 2, gpu,
                                     dekoAlignUp(sizeof(BlurUniforms), DK_UNIFORM_BUF_ALIGNMENT));
            cmdbuf.bindTextures(DkStage_Fragment, 0, dkMakeTextureHandle(targets[src]->descriptorId, kDekoSamplerId));
            cmdbuf.draw(DkPrimitive_Triangles, 3, 1, 0, 0);
            src = 1 - src;
        }

        setBlending(true);

        return targets[src];
    }

    void DekoDrawRecorder::compositeShadow(DekoTarget *blurred, const BlurBox &box) {
        bindSurface(surface_);
        const Size2 viewport{float(frame_.framebufferW), float(frame_.framebufferH)};
        const ScissorRect blit = blitScissor(box, shadowTargetSize(), viewport, visibleScissor());
        if (blit.empty()) return;

        const EffectTarget space = surface_.effectTarget();
        const float top = float(space.y) / viewport.h;
        const float height = float(space.height) / viewport.h;
        const BlitRect rect{
            {float(space.x) / viewport.w, frame_.bottomUp ? 1.0f - top : top, float(space.width) / viewport.w,
             frame_.bottomUp ? -height : height}
        };
        const DkGpuAddr gpu = uniforms(&rect, sizeof(rect));
        if (!gpu) return;

        dk::CmdBuf cmdbuf = device_.cmdbuf;
        setScissor(localRegion(blit, space));
        pipelines_.bind(cmdbuf, DekoPipelineKind::Blit);
        cmdbuf.bindUniformBuffer(DkStage_Vertex, 1, gpu, dekoAlignUp(sizeof(BlitRect), DK_UNIFORM_BUF_ALIGNMENT));
        cmdbuf.bindTextures(DkStage_Fragment, 0, dkMakeTextureHandle(blurred->descriptorId, kDekoSamplerId));
        cmdbuf.draw(DkPrimitive_Triangles, 3, 1, 0, 0);
    }
}
