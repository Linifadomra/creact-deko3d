#ifndef CREACT_NX_PIPELINE_H
#define CREACT_NX_PIPELINE_H

#include "creact/assets.hpp"
#include "common.h"

#include <string>

namespace creact {
    enum class DekoPipelineKind {
        Box,
        Text,
        Image,
    };

    class DekoPipelines {
    public:
        bool load(dk::Device device,
                  dk::MemBlock codeMemory,
                  uint32_t codeMemorySize,
                  creact::IAssetSource &source,
                  const std::string &shaderDir,
                  std::string *error);

        void unload();

        bool ready() const { return ready_; }

        void bind(dk::CmdBuf cmdbuf, DekoPipelineKind kind) const;

        static uint32_t instanceStride(DekoPipelineKind kind);

    private:
        struct Program {
            dk::Shader vert;
            dk::Shader frag;
            bool valid = false;
        };

        bool loadProgram(dk::Device device,
                         creact::IAssetSource &source,
                         const std::string &shaderDir,
                         const char *stem,
                         Program &out,
                         std::string *error);

        bool loadShader(dk::Device device,
                        creact::IAssetSource &source,
                        const std::string &path,
                        dk::Shader &out,
                        std::string *error);

        const Program *programFor(DekoPipelineKind kind) const;

        Program box_;
        Program text_;
        Program image_;
        dk::MemBlock codeMemory_ = nullptr;
        uint8_t *codeCpu_ = nullptr;
        uint32_t codeMemorySize_ = 0;
        uint32_t codeUsed_ = 0;
        bool ready_ = false;
    };
}

#endif
