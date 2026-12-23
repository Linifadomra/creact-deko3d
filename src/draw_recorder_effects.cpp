#include "draw_recorder.h"

#include "diagnostics/log.h"
#include "render/backend/draw/layer_rect.h"

namespace creact {
    namespace {
        struct BlitRect {
            float rect[4];
        };

        void warnRootReadOnce() {
            diag::warnOnce("deko3d.effect.root-read",
                           "creact deko3d: a backdrop-filter or blend mode needs to read the window's pixels, but "
                           "no offscreen root layer was open; it is drawn without the backdrop");
        }

        bool contains(const LayerRect &outer, const ScissorRect &inner) {
            return inner.x >= outer.x && inner.y >= outer.y && inner.x + inner.w <= outer.x + outer.w &&
                   inner.y + inner.h <= outer.y + outer.h;
        }

        ScissorRect validRect(const LayerRect &r) {
            return ScissorRect{r.x, r.y, r.w, r.h};
        }

        BlendMode fixedBlendOf(const LayerEffect &effect) {
            return effect.fixedBlend() ? effect.blend : BlendMode::Normal;
        }

        BlitRect blitRectOf(const ScissorRect &src, int srcW, int srcH, bool flip) {
            const float top = float(src.y) / float(srcH);
            const float height = float(src.h) / float(srcH);

            return BlitRect{
                {float(src.x) / float(srcW), flip ? 1.0f - top : top, float(src.w) / float(srcW),
                 flip ? -height : height}
            };
        }
    }

    EffectFrame DekoDrawRecorder::effectFrame() const {
        return EffectFrame{frame_.framebufferW, frame_.framebufferH, frame_.scale.x, frame_.scale.y, frame_.bottomUp};
    }

    void DekoDrawRecorder::blitInto(DekoTarget *into, const ScissorRect &dst, uint32_t source, const ScissorRect &src,
                                    int srcW, int srcH) {
        if (dst.empty() || src.empty() || srcW <= 0 || srcH <= 0) return;

        const BlitRect rect = blitRectOf(src, srcW, srcH, frame_.bottomUp);
        const DkGpuAddr gpu = uniforms(&rect, sizeof(rect));
        if (!gpu) return;

        dk::CmdBuf cmdbuf = device_.cmdbuf;
        bindTarget(into);
        const float viewportY = frame_.bottomUp ? float(into->height - dst.y - dst.h) : float(dst.y);
        cmdbuf.setViewports(0, {DkViewport{float(dst.x), viewportY, float(dst.w), float(dst.h), 0.0f, 1.0f}});
        setScissor(dst);
        setBlending(false);
        pipelines_.bind(cmdbuf, DekoPipelineKind::Blit);
        cmdbuf.bindUniformBuffer(DkStage_Vertex, 1, gpu, dekoAlignUp(sizeof(BlitRect), DK_UNIFORM_BUF_ALIGNMENT));
        cmdbuf.bindTextures(DkStage_Fragment, 0, dkMakeTextureHandle(source, kDekoSamplerId));
        cmdbuf.draw(DkPrimitive_Triangles, 3, 1, 0, 0);
        setBlending(true);
    }

    void DekoDrawRecorder::effectPass(const ScissorRect &scissor, const EffectUniforms &u, uint32_t source,
                                      uint32_t backdrop) {
        const DkGpuAddr gpu = uniforms(&u, sizeof(u));
        if (!gpu) return;

        dk::CmdBuf cmdbuf = device_.cmdbuf;
        setScissor(scissor);
        pipelines_.bind(cmdbuf, DekoPipelineKind::Effect);
        cmdbuf.bindUniformBuffer(DkStage_Fragment, 2, gpu,
                                 dekoAlignUp(sizeof(EffectUniforms), DK_UNIFORM_BUF_ALIGNMENT));
        cmdbuf.bindTextures(
            DkStage_Fragment, 0,
            {dkMakeTextureHandle(source, kDekoSamplerId), dkMakeTextureHandle(backdrop, kDekoSamplerId)});
        cmdbuf.draw(DkPrimitive_Triangles, 3, 1, 0, 0);
    }

    void DekoDrawRecorder::blurPasses(const EffectFrame &local, DekoTarget *source, DekoTarget *via, DekoTarget *into,
                                      const BlurArea &area, float sigma) {
        setBlending(false);
        bindTarget(via);
        effectPass(blurRows(local, area.region, area.draw, sigma),
                   blurPassUniforms(local, area.region, BlurAxis::Horizontal, sigma), source->descriptorId,
                   source->descriptorId);
        bindTarget(into);
        effectPass(area.draw, blurPassUniforms(local, area.region, BlurAxis::Vertical, sigma), via->descriptorId,
                   via->descriptorId);
        setBlending(true);
    }

    DekoTarget *DekoDrawRecorder::blurAtFullSize(const EffectFrame &local, DekoTarget *source, const BlurArea &area,
                                                 float sigma) {
        DekoTarget *via = beginTarget(DekoTargetFormat::Color, local.width, local.height);
        DekoTarget *into = via ? beginTarget(DekoTargetFormat::Color, local.width, local.height) : nullptr;
        if (into) blurPasses(local, source, via, into, area, sigma);

        releaseTarget(via);

        return into;
    }

    DekoTarget *DekoDrawRecorder::blurDownsampled(const EffectFrame &local, DekoTarget *source, const BlurArea &area,
                                                  float sigma, int levels) {
        const DownsampledBlur plan = planDownsampledBlur(local, area.region, area.draw, sigma, levels);
        DekoTarget *out = beginTarget(DekoTargetFormat::Color, local.width, local.height);
        DekoTarget *a = out ? beginTarget(DekoTargetFormat::Color, plan.reduced.width, plan.reduced.height) : nullptr;
        DekoTarget *b = a ? beginTarget(DekoTargetFormat::Color, plan.reduced.width, plan.reduced.height) : nullptr;
        if (!b) {
            releaseTarget(out);
            releaseTarget(a);

            return nullptr;
        }

        DekoTarget *from = source;
        ScissorRect fromRect = plan.work;
        DekoTarget *level = a;
        for (int step = 1; step <= levels; ++step) {
            level = step % 2 == 1 ? a : b;
            const ScissorRect to = downsampledRegion(plan.work, step);
            blitInto(level, to, from->descriptorId, fromRect, from->width, from->height);
            from = level;
            fromRect = to;
        }

        DekoTarget *other = level == a ? b : a;
        blurPasses(plan.reduced, level, other, level, BlurArea{plan.region, plan.draw}, sigma);
        blitInto(out, upsampledRegion(plan.visible, levels), level->descriptorId, plan.visible, level->width,
                 level->height);
        releaseTarget(a);
        releaseTarget(b);

        return out;
    }

    DekoTarget *DekoDrawRecorder::blurTarget(const EffectFrame &local, DekoTarget *source, const BlurArea &area,
                                             float sigma) {
        const int levels = blurDownsampleLevels(local, sigma);
        if (levels == 0) return blurAtFullSize(local, source, area, sigma);

        return blurDownsampled(local, source, area, sigma, levels);
    }

    void DekoDrawRecorder::compositeEffect(const DekoSurface &into, const ScissorRect &draw, const EffectUniforms &u,
                                           uint32_t source, uint32_t backdrop, bool opaque, BlendMode fixedBlend) {
        bindSurface(into);
        if (opaque) setBlending(false);
        else bindBlend(fixedBlend);

        effectPass(localRegion(draw, into.effectTarget()), u, source, backdrop);
        setBlending(true);
        bindBlend(BlendMode::Normal);
        applyScissor();
    }

    void DekoDrawRecorder::drawLayerShadow(const LayerEffect &effect, const DekoSurface &layer, const BlurArea &area) {
        const EffectFrame frame = effectFrame();
        const EffectTarget src = layer.effectTarget();
        const DekoSurface parent = surface_;
        DekoTarget *blurred = nullptr;
        if (shadowBlurs(effect, frame)) {
            const ScissorRect reads = shadowSource(area.draw, area.region, frame, effect.shadow);
            if (reads.empty()) return;

            blurred = blurTarget(localFrame(frame, src), layer.target,
                                 BlurArea{localRegion(area.region, src), localRegion(reads, src)}, effect.shadow.sigma);
        }

        const uint32_t source = (blurred ? blurred : layer.target)->descriptorId;
        compositeEffect(parent, area.draw,
                        shadowUniforms(frame, effect, src, parent.effectTarget(), area.region, clips_.uniforms()),
                        source, source, false, fixedBlendOf(effect));
        releaseTarget(blurred);
    }

    DekoTarget *DekoDrawRecorder::backdropForBlend(const DekoSurface &parent, const EffectTarget &space,
                                                   const ScissorRect &draw) {
        if (!parent.target) {
            warnRootReadOnce();

            return nullptr;
        }

        DekoTarget *backdrop = beginTarget(DekoTargetFormat::Color, space.width, space.height);
        if (!backdrop) return nullptr;

        const EffectTarget from = parent.effectTarget();
        blitInto(backdrop, localRegion(draw, space), parent.target->descriptorId, localRegion(draw, from), from.width,
                 from.height);

        return backdrop;
    }

    bool DekoDrawRecorder::endLayerWithEffect(const DrawCmd &cmd, const DekoSurface &layer, const ClipRect &bounds) {
        const LayerEffect *effect = entryAt(list_.effects(), cmd.effect);
        if (!effect || !pipelines_.effectsReady()) return false;

        const EffectFrame frame = effectFrame();
        const EffectTarget src = layer.effectTarget();
        const ScissorRect region = effectRegion(bounds, frame);
        const ScissorRect draw = intersect(region, visibleScissor());
        if (draw.empty()) return true;

        if (effect->shadow.present) drawLayerShadow(*effect, layer, BlurArea{region, draw});

        const DekoSurface parent = surface_;
        DekoTarget *blurred = nullptr;
        if (effectBlurs(*effect, frame)) {
            blurred = blurTarget(localFrame(frame, src), layer.target,
                                 BlurArea{localRegion(region, src), localRegion(draw, src)}, effect->blur);
        }

        DekoTarget *backdrop = effect->readsBackdrop() ? backdropForBlend(parent, src, draw) : nullptr;
        const uint32_t source = (blurred ? blurred : layer.target)->descriptorId;
        const bool inShader = backdrop != nullptr;
        const EffectUniforms u = compositeUniforms(frame, *effect, src, parent.effectTarget(), inShader,
                                                   clips_.uniforms());
        compositeEffect(parent, draw, u, source, backdrop ? backdrop->descriptorId : source, inShader,
                        fixedBlendOf(*effect));
        releaseTarget(blurred);
        releaseTarget(backdrop);

        return true;
    }

    DekoTarget *DekoDrawRecorder::copyForBackdrop(const DekoSurface &source, const ScissorRect &needed,
                                                  const ScissorRect &region, EffectTarget &space) {
        const EffectFrame frame = effectFrame();
        space = EffectTarget{
            region.x, region.y, layerTargetExtent(region.w, frame.width), layerTargetExtent(region.h, frame.height)
        };
        DekoTarget *copy = beginTarget(DekoTargetFormat::Color, space.width, space.height);
        if (!copy) return nullptr;

        const EffectTarget from = source.effectTarget();
        const ScissorRect visible = intersect(needed, validRect(source.rect));
        blitInto(copy, localRegion(visible, space), source.target->descriptorId, localRegion(visible, from), from.width,
                 from.height);

        return copy;
    }

    void DekoDrawRecorder::drawBackdrop(const DrawCmd &cmd) {
        const LayerEffect *effect = entryAt(list_.effects(), cmd.effect);
        if (!effect || !pipelines_.effectsReady()) return;

        const DekoSurface source = layers_.below(effect->fromParent ? 1 : 0);
        if (!source.target) {
            warnRootReadOnce();

            return;
        }

        const EffectFrame frame = effectFrame();
        const ScissorRect region = effectRegion(cmd.clip, frame);
        const ScissorRect draw = intersect(region, visibleScissor());
        if (draw.empty()) return;

        const DekoSurface current = surface_;
        const bool blurs = effectBlurs(*effect, frame);
        const ScissorRect needed = blurs ? blurReachable(frame, region, draw, effect->blur) : draw;
        const bool inPlace = contains(source.rect, needed) && (blurs || source.target != current.target);
        EffectTarget space = source.effectTarget();
        DekoTarget *copy = inPlace ? nullptr : copyForBackdrop(source, needed, region, space);
        DekoTarget *input = inPlace ? source.target : copy;
        DekoTarget *blurred = nullptr;
        if (input && blurs) {
            blurred = blurTarget(localFrame(frame, space), input,
                                 BlurArea{localRegion(region, space), localRegion(draw, space)}, effect->blur);
            input = blurred;
        }

        if (input) {
            const EffectUniforms u = compositeUniforms(frame, *effect, space, current.effectTarget(), false,
                                                       clips_.uniforms());
            compositeEffect(current, draw, u, input->descriptorId, input->descriptorId, false, BlendMode::Normal);
        } else {
            bindSurface(current);
            applyScissor();
        }

        releaseTarget(blurred);
        releaseTarget(copy);
    }
}
