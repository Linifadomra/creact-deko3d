#include "render_targets.h"

#include "diagnostics/log.h"

#include <algorithm>
#include <optional>

namespace creact {
    namespace {
        DkImageFormat dekoFormat(DekoTargetFormat format) {
            return format == DekoTargetFormat::Shadow ? DkImageFormat_RGBA16_Float : DkImageFormat_RGBA8_Unorm;
        }
    }

    DekoRenderTargets::DekoRenderTargets() : slots_(kDekoFirstTargetId, kDekoDescriptorCount) {
    }

    bool DekoRenderTargets::create(DekoDevice &device, std::string *error) {
        destroy();
        memory_ = dk::MemBlockMaker{device.device, dekoAlignUp(kDekoTargetMemorySize, DK_MEMBLOCK_ALIGNMENT)}
                      .setFlags(DkMemBlockFlags_GpuCached | DkMemBlockFlags_Image)
                      .create();
        if (!memory_) {
            if (error) *error = "deko3d: render target memory allocation failed";

            return false;
        }

        device_ = &device;
        heap_.reset(kDekoTargetMemorySize);
        slots_.reset();

        return true;
    }

    void DekoRenderTargets::destroy() {
        color_.forget();
        shadow_.forget();
        owned_.clear();
        retiredSlots_.clear();
        heap_.reset(0);
        slots_.reset();
        memory_ = nullptr;
        device_ = nullptr;
    }

    LayerPool<DekoTarget *> &DekoRenderTargets::poolFor(DekoTargetFormat format) {
        return format == DekoTargetFormat::Shadow ? shadow_ : color_;
    }

    DekoTarget *DekoRenderTargets::acquire(DekoTargetFormat format, int width, int height) {
        if (!device_) return nullptr;

        return poolFor(format).acquire(width, height,
                                       [&](int w, int h) { return allocateOrEvict(dekoFormat(format), w, h); });
    }

    void DekoRenderTargets::release(DekoTargetFormat format, DekoTarget *target) {
        if (target) poolFor(format).release(target);
    }

    void DekoRenderTargets::endFrame() {
        for (uint32_t slot: retiredSlots_) slots_.release(slot);
        retiredSlots_.clear();
        const auto destroy = [this](DekoTarget *target, int, int) { free(target); };
        color_.endFrame(destroy);
        shadow_.endFrame(destroy);
    }

    DekoTarget *DekoRenderTargets::allocateOrEvict(DkImageFormat format, int width, int height) {
        if (DekoTarget *target = allocate(format, width, height)) return target;

        const auto destroy = [this](DekoTarget *target, int, int) { free(target); };
        if (color_.dropFree(destroy) + shadow_.dropFree(destroy) == 0) return nullptr;

        return allocate(format, width, height);
    }

    DekoTarget *DekoRenderTargets::allocate(DkImageFormat format, int width, int height) {
        dk::ImageLayout layout;
        dk::ImageLayoutMaker{device_->device}
            .setFlags(DkImageFlags_UsageRender)
            .setFormat(format)
            .setDimensions(static_cast<uint32_t>(width), static_cast<uint32_t>(height))
            .initialize(layout);
        auto target = std::make_unique<DekoTarget>();
        target->memorySize = static_cast<uint32_t>(layout.getSize());
        const std::optional<uint32_t> offset = heap_.allocate(target->memorySize, layout.getAlignment());
        const std::optional<uint32_t> slot = offset ? slots_.acquire() : std::nullopt;
        if (!slot) {
            if (offset) heap_.release(*offset, target->memorySize);

            diag::warnOnce("deko3d.render-target",
                           "creact deko3d: no memory or descriptor left for a %dx%d offscreen target; the layer is "
                           "drawn without isolation",
                           width, height);

            return nullptr;
        }

        target->memoryOffset = *offset;
        target->descriptorId = *slot;
        target->width = width;
        target->height = height;
        target->image.initialize(layout, memory_, target->memoryOffset);
        dk::ImageView view{target->image};
        device_->imageDescriptors()[target->descriptorId].initialize(view);
        owned_.push_back(std::move(target));

        return owned_.back().get();
    }

    void DekoRenderTargets::free(DekoTarget *target) {
        auto it = std::find_if(owned_.begin(), owned_.end(),
                               [target](const std::unique_ptr<DekoTarget> &t) { return t.get() == target; });
        if (it == owned_.end()) return;

        heap_.release(target->memoryOffset, target->memorySize);
        retiredSlots_.push_back(target->descriptorId);
        owned_.erase(it);
    }
}
