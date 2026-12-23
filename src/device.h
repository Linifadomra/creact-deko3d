#ifndef CREACT_NX_DEVICE_H
#define CREACT_NX_DEVICE_H

#include "gpu_memory.h"

#include <string>

namespace creact {
    class DekoDevice final : public DekoImageUploader {
    public:
        static constexpr uint32_t kTransferCmdMemorySize = 64u << 10;

        bool create(void *nativeDevice, void *nativeQueue, std::string *error);

        void destroy();

        bool uploadImage(dk::Image &image, const void *pixels, uint32_t byteSize, uint32_t width,
                         uint32_t height) override;

        dk::ImageDescriptor *imageDescriptors();

        DkGpuAddr imageDescriptorAddress();

        DkGpuAddr samplerDescriptorAddress();

        dk::Device device;
        dk::Queue queue;
        dk::UniqueCmdBuf cmdbuf;
        dk::UniqueMemBlock codeMemory;
        dk::UniqueMemBlock cmdMemory;
        dk::UniqueMemBlock scratchMemory;
        dk::UniqueMemBlock imageMemory;

    private:
        bool adoptOrCreate(void *nativeDevice, void *nativeQueue, std::string *error);

        bool allocateMemory(std::string *error);

        void initSampler();

        dk::UniqueDevice ownedDevice_;
        dk::UniqueQueue ownedQueue_;
        dk::UniqueCmdBuf transferCmdbuf_;
        dk::UniqueMemBlock stagingMemory_;
        dk::UniqueMemBlock descriptorMemory_;
        uint32_t imageDescriptorOffset_ = 0;
        bool ready_ = false;
    };
}

#endif
