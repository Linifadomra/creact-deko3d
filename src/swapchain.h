#ifndef CREACT_NX_SWAPCHAIN_H
#define CREACT_NX_SWAPCHAIN_H

#include "gpu_memory.h"

namespace creact {
    class DekoSwapchain {
    public:
        bool ensure(dk::Device device, void *nativeWindow, int w, int h);

        void destroy();

        int acquire(dk::Queue queue);

        void present(dk::Queue queue, int slot);

        const DkImageView *view(int slot) const { return &views_[slot]; }

    private:
        dk::UniqueMemBlock memory_;
        dk::UniqueSwapchain swapchain_;
        dk::Image images_[kDekoSwapchainImages];
        DkImageView views_[kDekoSwapchainImages]{};
        int w_ = 0;
        int h_ = 0;
    };
}

#endif
