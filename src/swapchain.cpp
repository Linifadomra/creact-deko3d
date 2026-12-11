#include "swapchain.h"

#include "diagnostics/log.h"

namespace creact {
    bool DekoSwapchain::ensure(dk::Device device, void *nativeWindow, int w, int h) {
        if (swapchain_ &&w
        ==
        w_ &&h
        ==
        h_
        )
        return true;

        destroy();
        dk::ImageLayout layout;
        dk::ImageLayoutMaker{device}
                .setFlags(DkImageFlags_UsageRender | DkImageFlags_UsagePresent | DkImageFlags_HwCompression)
                .setFormat(DkImageFormat_RGBA8_Unorm)
                .setDimensions(static_cast<uint32_t>(w), static_cast<uint32_t>(h))
                .initialize(layout);
        const uint32_t imageSize = dekoAlignUp(static_cast<uint32_t>(layout.getSize()), layout.getAlignment());
        memory_ = dk::MemBlockMaker{device, dekoAlignUp(imageSize * kDekoSwapchainImages, DK_MEMBLOCK_ALIGNMENT)}
                .setFlags(DkMemBlockFlags_GpuCached | DkMemBlockFlags_Image)
                .create();
        if (!memory_) {
            CREACT_LOG_ERROR("creact deko3d: framebuffer memory allocation failed");

            return false;
        }

        DkImage const *images[kDekoSwapchainImages];
        for (uint32_t i = 0; i < kDekoSwapchainImages; ++i) {
            images_[i].initialize(layout, memory_, i * imageSize);
            views_[i] = dk::ImageView{images_[i]};
            images[i] = &images_[i];
        }

        swapchain_ = dk::SwapchainMaker{device, nativeWindow, images, kDekoSwapchainImages}.create();
        if (!swapchain_) {
            CREACT_LOG_ERROR("creact deko3d: swapchain creation failed");

            return false;
        }

        w_ = w;
        h_ = h;

        return true;
    }

    int DekoSwapchain::acquire(dk::Queue queue) {
        const int slot = queue.acquireImage(swapchain_);

        return (slot >= 0 && static_cast<uint32_t>(slot) < kDekoSwapchainImages) ? slot : -1;
    }

    void DekoSwapchain::present(dk::Queue queue, int slot) {
        queue.presentImage(swapchain_, slot);
    }

    void DekoSwapchain::destroy() {
        if (swapchain_) {
            swapchain_.destroy();
            swapchain_ = nullptr;
        }

        memory_ = nullptr;
        w_ = 0;
        h_ = 0;
    }
}
