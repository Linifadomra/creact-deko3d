#ifndef CREACT_NX_RENDER_TARGETS_H
#define CREACT_NX_RENDER_TARGETS_H

#include "device.h"
#include "image_heap.h"
#include "render/backend/layer_pool.h"

#include <memory>
#include <string>
#include <vector>

namespace creact {
    struct DekoTarget {
        dk::Image image;
        uint32_t descriptorId = 0;
        uint32_t memoryOffset = 0;
        uint32_t memorySize = 0;
        int width = 0;
        int height = 0;
    };

    enum class DekoTargetFormat {
        Color,
        Shadow,
    };

    class DekoRenderTargets {
    public:
        DekoRenderTargets();

        bool create(DekoDevice &device, std::string *error);

        void destroy();

        DekoTarget *acquire(DekoTargetFormat format, int width, int height);

        void release(DekoTargetFormat format, DekoTarget *target);

        void endFrame();

    private:
        DekoTarget *allocate(DkImageFormat format, int width, int height);

        DekoTarget *allocateOrEvict(DkImageFormat format, int width, int height);

        void free(DekoTarget *target);

        LayerPool<DekoTarget *> &poolFor(DekoTargetFormat format);

        DekoDevice *device_ = nullptr;
        dk::UniqueMemBlock memory_;
        ImageHeap heap_;
        DescriptorSlots slots_;
        std::vector<std::unique_ptr<DekoTarget>> owned_;
        std::vector<uint32_t> retiredSlots_;
        LayerPool<DekoTarget *> color_;
        LayerPool<DekoTarget *> shadow_;
    };
}

#endif
