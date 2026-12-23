#ifndef CREACT_NX_PIPELINE_H
#define CREACT_NX_PIPELINE_H

#include "creact/assets.hpp"
#include "gpu_memory.h"

#include <string>

namespace creact {
    enum class DekoPipelineKind {
        Box,
        Text,
        Image,
        Effect,
        Blur,
        Blit,
    };

    class DekoPipelines {
    public:
        bool load(dk::MemBlock codeMemory, uint32_t codeMemorySize, creact::IAssetSource &source,
                  const std::string &shaderDir, std::string *error);

        void unload();

        bool ready() const { return ready_; }

        bool effectsReady() const { return effect_.valid && blit_.valid; }

        bool shadowsReady() const { return blur_.valid && blit_.valid; }

        void bind(dk::CmdBuf cmdbuf, DekoPipelineKind kind) const;

        static uint32_t instanceStride(DekoPipelineKind kind);

    private:
        struct Program {
            dk::Shader vert;
            dk::Shader frag;
            bool valid = false;
        };

        bool loadProgram(creact::IAssetSource &source, const std::string &shaderDir, const char *stem, Program &out,
                         std::string *error);

        bool loadShader(creact::IAssetSource &source, const std::string &path, dk::Shader &out, std::string *error);

        void loadOptional(creact::IAssetSource &source, const std::string &shaderDir, const char *stem, Program &out);

        void warnMissingOptional() const;

        const Program *programFor(DekoPipelineKind kind) const;

        Program box_;
        Program text_;
        Program image_;
        Program effect_;
        Program blur_;
        Program blit_;
        dk::MemBlock codeMemory_ = nullptr;
        uint8_t *codeCpu_ = nullptr;
        uint32_t codeMemorySize_ = 0;
        uint32_t codeUsed_ = 0;
        bool ready_ = false;
    };
}

#endif
