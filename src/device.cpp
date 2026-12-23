#include "device.h"

#include "diagnostics/log.h"

#include <cstring>

namespace creact {
    namespace {
        dk::UniqueMemBlock makeMemory(dk::Device device, uint32_t size, uint32_t flags) {
            return dk::MemBlockMaker{device, dekoAlignUp(size, DK_MEMBLOCK_ALIGNMENT)}.setFlags(flags).create();
        }

        constexpr uint32_t kCpuVisible = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;

        uint32_t descriptorMemorySize() {
            return kDekoDescriptorCount * static_cast<uint32_t>(sizeof(dk::ImageDescriptor)) +
                   dekoAlignUp(static_cast<uint32_t>(sizeof(dk::SamplerDescriptor)), DK_IMAGE_DESCRIPTOR_ALIGNMENT);
        }
    }

    bool DekoDevice::create(void *nativeDevice, void *nativeQueue, std::string *error) {
        if (!adoptOrCreate(nativeDevice, nativeQueue, error) || !allocateMemory(error)) return false;

        cmdbuf = dk::CmdBufMaker{device}.create();
        transferCmdbuf_ = dk::CmdBufMaker{device}.create();
        if (!cmdbuf || !transferCmdbuf_) {
            if (error) *error = "deko3d: dk::CmdBufMaker failed";

            return false;
        }

        initSampler();
        ready_ = true;

        return true;
    }

    bool DekoDevice::adoptOrCreate(void *nativeDevice, void *nativeQueue, std::string *error) {
        if (nativeDevice) {
            device = dk::Device{static_cast<DkDevice>(nativeDevice)};
            queue = dk::Queue{static_cast<DkQueue>(nativeQueue)};

            return true;
        }

        ownedDevice_ = dk::DeviceMaker{}.create();
        if (!ownedDevice_) {
            if (error) *error = "deko3d: dk::DeviceMaker failed";

            return false;
        }

        ownedQueue_ = dk::QueueMaker{ownedDevice_}.setFlags(DkQueueFlags_Graphics).create();
        if (!ownedQueue_) {
            if (error) *error = "deko3d: dk::QueueMaker failed";

            return false;
        }

        device = static_cast<dk::Device &>(ownedDevice_);
        queue = static_cast<dk::Queue &>(ownedQueue_);

        return true;
    }

    bool DekoDevice::allocateMemory(std::string *error) {
        codeMemory = makeMemory(device, kDekoCodeMemorySize + DK_SHADER_CODE_UNUSABLE_SIZE,
                                kCpuVisible | DkMemBlockFlags_Code);
        cmdMemory = makeMemory(device, kDekoCmdMemorySize + kTransferCmdMemorySize, kCpuVisible);
        scratchMemory = makeMemory(device, kDekoScratchMemorySize, kCpuVisible);
        stagingMemory_ = makeMemory(device, kDekoStagingMemorySize, kCpuVisible);
        descriptorMemory_ = makeMemory(device, descriptorMemorySize(), kCpuVisible);
        imageMemory = makeMemory(device, kDekoImageMemorySize, DkMemBlockFlags_GpuCached | DkMemBlockFlags_Image);
        if (codeMemory && cmdMemory && scratchMemory && stagingMemory_ && descriptorMemory_ && imageMemory) return true;

        if (error) *error = "deko3d: memory block allocation failed";

        return false;
    }

    void DekoDevice::initSampler() {
        imageDescriptorOffset_ = dekoAlignUp(static_cast<uint32_t>(sizeof(dk::SamplerDescriptor)),
                                             DK_IMAGE_DESCRIPTOR_ALIGNMENT);
        auto *samplers = static_cast<dk::SamplerDescriptor *>(descriptorMemory_.getCpuAddr());
        dk::Sampler sampler;
        sampler.setFilter(DkFilter_Linear, DkFilter_Linear, DkMipFilter_None);
        sampler.setWrapMode(DkWrapMode_ClampToEdge, DkWrapMode_ClampToEdge, DkWrapMode_ClampToEdge);
        samplers[kDekoSamplerId].initialize(sampler);
    }

    void DekoDevice::destroy() {
        if (queue) queue.waitIdle();

        imageMemory = nullptr;
        stagingMemory_ = nullptr;
        descriptorMemory_ = nullptr;
        scratchMemory = nullptr;
        cmdMemory = nullptr;
        codeMemory = nullptr;
        transferCmdbuf_ = nullptr;
        cmdbuf = nullptr;
        queue = nullptr;
        device = nullptr;
        ownedQueue_ = nullptr;
        ownedDevice_ = nullptr;
        ready_ = false;
    }

    dk::ImageDescriptor *DekoDevice::imageDescriptors() {
        return reinterpret_cast<dk::ImageDescriptor *>(static_cast<uint8_t *>(descriptorMemory_.getCpuAddr()) +
                                                       imageDescriptorOffset_);
    }

    DkGpuAddr DekoDevice::imageDescriptorAddress() {
        return descriptorMemory_.getGpuAddr() + imageDescriptorOffset_;
    }

    DkGpuAddr DekoDevice::samplerDescriptorAddress() {
        return descriptorMemory_.getGpuAddr();
    }

    bool DekoDevice::uploadImage(dk::Image &image, const void *pixels, uint32_t byteSize, uint32_t width,
                                 uint32_t height) {
        if (!ready_ || !pixels || byteSize == 0) return false;

        if (byteSize > kDekoStagingMemorySize) {
            CREACT_LOG_ERROR("creact deko3d: image too large for the staging buffer");

            return false;
        }

        std::memcpy(stagingMemory_.getCpuAddr(), pixels, byteSize);
        transferCmdbuf_.clear();
        transferCmdbuf_.addMemory(cmdMemory, kDekoCmdMemorySize, kTransferCmdMemorySize);
        dk::ImageView view{image};
        transferCmdbuf_.copyBufferToImage(DkCopyBuf{stagingMemory_.getGpuAddr(), 0, 0}, view,
                                          DkImageRect{0, 0, 0, width, height, 1});
        transferCmdbuf_.barrier(DkBarrier_Full, DkInvalidateFlags_Image | DkInvalidateFlags_Descriptors);
        queue.submitCommands(transferCmdbuf_.finishList());
        queue.waitIdle();

        return true;
    }
}
