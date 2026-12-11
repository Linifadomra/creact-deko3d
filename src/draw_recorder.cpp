#include "draw_recorder.h"

#include "render/backend/unit_quad.h"

#include <cstring>

namespace creact {
    namespace {
        constexpr uint32_t kInstanceAlignment = 16;

        struct DekoGlobals {
            float viewportW;
            float viewportH;
            float pad0;
            float pad1;
        };

        template<typename Instance>
        uint32_t byteSize(const std::vector<Instance> &instances) {
            return static_cast<uint32_t>(instances.size() * sizeof(Instance));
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
    }

    DekoDrawRecorder::DekoDrawRecorder(DekoDevice &device, DekoLinearAllocator &scratch,
                                       const DekoPipelines &pipelines, DekoTextureCache &textures,
                                       const DrawList &list, const std::vector<TextInstance> &texts)
        : device_(device), scratch_(scratch), pipelines_(pipelines), textures_(textures), list_(list),
          texts_(texts), clips_(list.clipShapes()) {
    }

    bool DekoDrawRecorder::copyToScratch(const void *data, uint32_t bytes, uint32_t alignment, DkGpuAddr *gpu) {
        if (bytes == 0) return true;

        void *cpu = nullptr;
        if (!scratch_.allocate(bytes, alignment, &cpu, gpu)) return false;

        std::memcpy(cpu, data, bytes);

        return true;
    }

    bool DekoDrawRecorder::upload(const DekoFrame &frame) {
        const DekoGlobals globals{frame.logicalW, frame.logicalH, 0.0f, 0.0f};
        buffers_.globalsSize = dekoAlignUp(static_cast<uint32_t>(sizeof(DekoGlobals)), DK_UNIFORM_BUF_ALIGNMENT);
        void *cpu = nullptr;
        if (!scratch_.allocate(buffers_.globalsSize, DK_UNIFORM_BUF_ALIGNMENT, &cpu, &buffers_.globals)) return false;

        std::memcpy(cpu, &globals, sizeof(globals));

        return copyToScratch(kUnitQuadVertices, sizeof(kUnitQuadVertices), kInstanceAlignment, &buffers_.quadVertices)
               && copyToScratch(kUnitQuadIndices, sizeof(kUnitQuadIndices), kInstanceAlignment, &buffers_.quadIndices)
               && copyToScratch(list_.boxes().data(), byteSize(list_.boxes()), kInstanceAlignment, &buffers_.boxes)
               && copyToScratch(texts_.data(), byteSize(texts_), kInstanceAlignment, &buffers_.texts)
               && copyToScratch(list_.images().data(), byteSize(list_.images()), kInstanceAlignment,
                                &buffers_.images);
    }

    void DekoDrawRecorder::record(const DekoFrame &frame) {
        if (list_.commands().empty() || !upload(frame)) return;

        dk::CmdBuf cmdbuf = device_.cmdbuf;
        cmdbuf.bindUniformBuffer(DkStage_Vertex, 0, buffers_.globals, buffers_.globalsSize);
        cmdbuf.bindIdxBuffer(DkIdxFormat_Uint16, buffers_.quadIndices);
        bindClip(ClipShapeStack::none());
        ScissorStack scissors(frame.framebufferW, frame.framebufferH, frame.scale);
        for (const DrawCmd &cmd: list_.commands()) drawCommand(cmd, frame, scissors);
        bindBlend(BlendMode::Normal);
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

    void DekoDrawRecorder::bindClip(const ClipUniforms &uniforms) {
        const uint32_t size = dekoAlignUp(static_cast<uint32_t>(sizeof(ClipUniforms)), DK_UNIFORM_BUF_ALIGNMENT);
        void *cpu = nullptr;
        DkGpuAddr gpu = 0;
        if (!scratch_.allocate(size, DK_UNIFORM_BUF_ALIGNMENT, &cpu, &gpu)) return;

        std::memcpy(cpu, &uniforms, sizeof(uniforms));
        device_.cmdbuf.bindUniformBuffer(DkStage_Fragment, 0, gpu, size);
    }

    void DekoDrawRecorder::setScissor(const ScissorRect &r) {
        device_.cmdbuf.setScissors(0, {
                                       DkScissor{
                                           static_cast<uint32_t>(r.x), static_cast<uint32_t>(r.y),
                                           static_cast<uint32_t>(r.w), static_cast<uint32_t>(r.h)
                                       }
                                   });
    }

    void DekoDrawRecorder::drawCommand(const DrawCmd &cmd, const DekoFrame &frame, ScissorStack &scissors) {
        switch (cmd.kind) {
            case DrawKind::Box:
                drawInstances(DekoPipelineKind::Box, buffers_.boxes, cmd, list_.boxes().size(), 0);
                break;
            case DrawKind::Text:
            case DrawKind::TextShadow:
                if (frame.atlasReady) {
                    drawInstances(DekoPipelineKind::Text, buffers_.texts, cmd, texts_.size(), kDekoAtlasDescriptorId);
                }

                break;
            case DrawKind::Image:
            case DrawKind::ImageShadow:
                if (const DekoTexture *texture = textures_.resolve(cmd.texture)) {
                    bindBlend(cmd.blend);
                    drawInstances(DekoPipelineKind::Image, buffers_.images, cmd, list_.images().size(),
                                  texture->descriptorId);
                    bindBlend(BlendMode::Normal);
                }

                break;
            case DrawKind::BeginClip:
                scissors.push(cmd.clip);
                clips_.push(cmd.shape);
                setScissor(scissors.top());
                if (clips_.takeChanged()) bindClip(clips_.uniforms());
                break;
            case DrawKind::EndClip:
                scissors.pop();
                clips_.pop();
                setScissor(scissors.top());
                if (clips_.takeChanged()) bindClip(clips_.uniforms());
                break;
            case DrawKind::BeginLayer:
            case DrawKind::EndLayer:
            case DrawKind::Backdrop:
                break;
        }
    }

    void DekoDrawRecorder::drawInstances(DekoPipelineKind kind, DkGpuAddr instances, const DrawCmd &cmd, size_t total,
                                         uint32_t textureId) {
        if (!cmd.instanceCount || !instances || cmd.instanceFirst + cmd.instanceCount > total) return;

        dk::CmdBuf cmdbuf = device_.cmdbuf;
        const uint32_t stride = DekoPipelines::instanceStride(kind);
        pipelines_.bind(cmdbuf, kind);
        if (kind != DekoPipelineKind::Box) {
            cmdbuf.bindTextures(DkStage_Fragment, 0, dkMakeTextureHandle(textureId, kDekoSamplerId));
        }

        cmdbuf.bindVtxBuffer(0, buffers_.quadVertices, sizeof(kUnitQuadVertices));
        cmdbuf.bindVtxBuffer(1, instances + static_cast<DkGpuAddr>(cmd.instanceFirst) * stride,
                             static_cast<uint32_t>(cmd.instanceCount) * stride);
        cmdbuf.drawIndexed(DkPrimitive_Triangles, kUnitQuadIndexCount, static_cast<uint32_t>(cmd.instanceCount), 0,
                           0, 0);
    }
}
