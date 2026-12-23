#include "pipeline.h"

#include "diagnostics/log.h"
#include "render/backend/draw/draw_instances.h"
#include "render/backend/draw/draw_types.h"
#include "render/backend/unit_quad.h"

#include <array>
#include <cstring>
#include <vector>

namespace creact {
    namespace {
        template<typename Instance>
        constexpr auto attributesFor() {
            std::array<DkVtxAttribState, instanceAttributeCount<Instance>() + 1> attributes{};
            attributes[0] = DkVtxAttribState{0, 0, 0, DkVtxAttribSize_2x32, DkVtxAttribType_Float, 0};
            for (uint32_t i = 0; i < instanceAttributeCount<Instance>(); ++i) {
                attributes[i + 1] = DkVtxAttribState{
                    1, 0, static_cast<uint32_t>(attributeOffset(i)), DkVtxAttribSize_4x32, DkVtxAttribType_Float, 0
                };
            }

            return attributes;
        }

        template<typename Instance>
        constexpr std::array<DkVtxBufferState, 2> buffersFor() {
            return {{{sizeof(UnitQuadVertex), 0}, {sizeof(Instance), 1}}};
        }

        const auto kBoxAttribs = attributesFor<BoxInstance>();
        const auto kBoxBuffers = buffersFor<BoxInstance>();
        const auto kTextAttribs = attributesFor<TextInstance>();
        const auto kTextBuffers = buffersFor<TextInstance>();
        const auto kImageAttribs = attributesFor<ImageInstance>();
        const auto kImageBuffers = buffersFor<ImageInstance>();
    }

    uint32_t DekoPipelines::instanceStride(DekoPipelineKind kind) {
        switch (kind) {
            case DekoPipelineKind::Box: return sizeof(BoxInstance);
            case DekoPipelineKind::Text: return sizeof(TextInstance);
            case DekoPipelineKind::Image: return sizeof(ImageInstance);
            case DekoPipelineKind::Effect:
            case DekoPipelineKind::Blur:
            case DekoPipelineKind::Blit: break;
        }

        return 0;
    }

    bool DekoPipelines::loadShader(creact::IAssetSource &source, const std::string &path, dk::Shader &out,
                                   std::string *error) {
        std::vector<uint8_t> bytes;
        if (!source.read(path, bytes) || bytes.empty()) {
            if (error) *error = "deko3d: could not read shader " + path;

            return false;
        }

        const uint32_t offset = dekoAlignUp(codeUsed_, DK_SHADER_CODE_ALIGNMENT);
        const uint32_t size = static_cast<uint32_t>(bytes.size());
        if (offset > codeMemorySize_ || size > codeMemorySize_ - offset) {
            if (error) *error = "deko3d: shader code memory exhausted loading " + path;

            return false;
        }

        std::memcpy(codeCpu_ + offset, bytes.data(), bytes.size());
        codeUsed_ = offset + size;

        dk::ShaderMaker{codeMemory_, offset}.initialize(out);

        return true;
    }

    bool DekoPipelines::loadProgram(creact::IAssetSource &source, const std::string &shaderDir, const char *stem,
                                    Program &out, std::string *error) {
        const std::string vertPath = shaderDir + "/" + stem + ".vert.dksh";
        const std::string fragPath = shaderDir + "/" + stem + ".frag.dksh";
        if (!loadShader(source, vertPath, out.vert, error)) return false;

        if (!loadShader(source, fragPath, out.frag, error)) return false;

        out.valid = true;

        return true;
    }

    bool DekoPipelines::load(dk::MemBlock codeMemory, uint32_t codeMemorySize, creact::IAssetSource &source,
                             const std::string &shaderDir, std::string *error) {
        codeMemory_ = codeMemory;
        codeMemorySize_ = codeMemorySize;
        codeCpu_ = static_cast<uint8_t *>(codeMemory.getCpuAddr());
        codeUsed_ = 0;
        ready_ = false;

        if (!codeCpu_) {
            if (error) *error = "deko3d: shader code memory is not CPU-visible";

            return false;
        }

        if (!loadProgram(source, shaderDir, "box", box_, error)) return false;

        if (!loadProgram(source, shaderDir, "text", text_, error)) return false;

        if (!loadProgram(source, shaderDir, "image", image_, error)) return false;

        loadOptional(source, shaderDir, "effect", effect_);
        loadOptional(source, shaderDir, "blur", blur_);
        loadOptional(source, shaderDir, "blit", blit_);
        warnMissingOptional();
        ready_ = true;

        return true;
    }

    void DekoPipelines::loadOptional(creact::IAssetSource &source, const std::string &shaderDir, const char *stem,
                                     Program &out) {
        std::string error;
        if (!loadProgram(source, shaderDir, stem, out, &error)) out = Program{};
    }

    void DekoPipelines::warnMissingOptional() const {
        if (!effectsReady()) {
            CREACT_LOG_ERROR("creact deko3d: effect.dksh or blit.dksh is missing; filter, backdrop-filter, "
                             "clip-path and blend modes are skipped");
        }

        if (!shadowsReady()) {
            CREACT_LOG_ERROR("creact deko3d: blur.dksh or blit.dksh is missing; text and image shadows are skipped");
        }
    }

    void DekoPipelines::unload() {
        box_ = Program{};
        text_ = Program{};
        image_ = Program{};
        effect_ = Program{};
        blur_ = Program{};
        blit_ = Program{};
        codeMemory_ = nullptr;
        codeCpu_ = nullptr;
        codeMemorySize_ = 0;
        codeUsed_ = 0;
        ready_ = false;
    }

    const DekoPipelines::Program *DekoPipelines::programFor(DekoPipelineKind kind) const {
        switch (kind) {
            case DekoPipelineKind::Box: return &box_;
            case DekoPipelineKind::Text: return &text_;
            case DekoPipelineKind::Image: return &image_;
            case DekoPipelineKind::Effect: return &effect_;
            case DekoPipelineKind::Blur: return &blur_;
            case DekoPipelineKind::Blit: return &blit_;
        }

        return nullptr;
    }

    void DekoPipelines::bind(dk::CmdBuf cmdbuf, DekoPipelineKind kind) const {
        const Program *program = programFor(kind);
        if (!program || !program->valid) return;

        cmdbuf.bindShaders(DkStageFlag_GraphicsMask, {&program->vert, &program->frag});

        switch (kind) {
            case DekoPipelineKind::Box:
                cmdbuf.bindVtxAttribState(kBoxAttribs);
                cmdbuf.bindVtxBufferState(kBoxBuffers);
                break;
            case DekoPipelineKind::Text:
                cmdbuf.bindVtxAttribState(kTextAttribs);
                cmdbuf.bindVtxBufferState(kTextBuffers);
                break;
            case DekoPipelineKind::Image:
                cmdbuf.bindVtxAttribState(kImageAttribs);
                cmdbuf.bindVtxBufferState(kImageBuffers);
                break;
            case DekoPipelineKind::Effect:
            case DekoPipelineKind::Blur:
            case DekoPipelineKind::Blit:
                cmdbuf.bindVtxAttribState(nullptr);
                cmdbuf.bindVtxBufferState(nullptr);
                break;
        }
    }
}
