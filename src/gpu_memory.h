#ifndef CREACT_NX_GPU_MEMORY_H
#define CREACT_NX_GPU_MEMORY_H

#include <deko3d.hpp>

#include <cstdint>

namespace creact {
    constexpr uint32_t kDekoCodeMemorySize = 1u << 20;
    constexpr uint32_t kDekoCmdMemorySize = 3u << 20;
    constexpr uint32_t kDekoScratchMemorySize = 8u << 20;
    constexpr uint32_t kDekoStagingMemorySize = 16u << 20;
    constexpr uint32_t kDekoImageMemorySize = 48u << 20;
    constexpr uint32_t kDekoTargetMemorySize = 64u << 20;
    constexpr uint32_t kDekoSwapchainImages = 2;
    constexpr uint32_t kDekoMaxTextures = 62;
    constexpr uint32_t kDekoAtlasDescriptorId = 0;
    constexpr uint32_t kDekoColorAtlasDescriptorId = 1;
    constexpr uint32_t kDekoFirstTextureId = 2;
    constexpr uint32_t kDekoSamplerId = 0;
    constexpr uint32_t kDekoMaxTargets = 32;
    constexpr uint32_t kDekoFirstTargetId = kDekoFirstTextureId + kDekoMaxTextures;
    constexpr uint32_t kDekoDescriptorCount = kDekoFirstTargetId + kDekoMaxTargets;

    inline uint32_t dekoAlignUp(uint32_t value, uint32_t alignment) {
        if (alignment == 0) return value;

        return (value + alignment - 1u) & ~(alignment - 1u);
    }

    class DekoLinearAllocator {
    public:
        void reset(void *cpuBase, DkGpuAddr gpuBase, uint32_t size) {
            cpuBase_ = static_cast<uint8_t *>(cpuBase);
            gpuBase_ = gpuBase;
            size_ = size;
            offset_ = 0;
        }

        void rewind() { offset_ = 0; }

        bool allocate(uint32_t bytes, uint32_t alignment, void **cpuOut, DkGpuAddr *gpuOut) {
            if (!cpuBase_ || bytes == 0) return false;

            const uint32_t start = dekoAlignUp(offset_, alignment);
            if (start > size_ || bytes > size_ - start) return false;

            if (cpuOut) *cpuOut = cpuBase_ + start;

            if (gpuOut) *gpuOut = gpuBase_ + start;

            offset_ = start + bytes;

            return true;
        }

    private:
        uint8_t *cpuBase_ = nullptr;
        DkGpuAddr gpuBase_ = 0;
        uint32_t size_ = 0;
        uint32_t offset_ = 0;
    };

    class DekoImageUploader {
    public:
        virtual ~DekoImageUploader() = default;

        virtual bool uploadImage(dk::Image &image, const void *pixels, uint32_t byteSize, uint32_t width,
                                 uint32_t height) = 0;
    };
}

#endif
