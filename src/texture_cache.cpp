#include "texture_cache.h"

#include "diagnostics/log.h"
#include "render/image_decode.h"

#include <memory>
#include <vector>

namespace creact {
    DekoTextureCache::DekoTextureCache() : slots_(kDekoFirstTextureId, kDekoDescriptorCount) {
    }

    void DekoTextureCache::attach(DekoDevice *device, IAssetSource *assets) {
        device_ = device;
        assets_ = assets;
        heap_.reset(kDekoImageMemorySize);
        slots_.reset();
    }

    void DekoTextureCache::reset() {
        textures_.clear();
        failed_.clear();
        tokens_.clear();
        heap_.reset(0);
        slots_.reset();
        device_ = nullptr;
    }

    std::optional<uint32_t> DekoTextureCache::reserveImageMemory(uint32_t bytes, uint32_t alignment) {
        return heap_.allocate(bytes, alignment);
    }

    const DekoTexture *DekoTextureCache::resolve(void *token) {
        const std::string *asset = tokens_.assetFor(token);
        if (!asset || !device_) return nullptr;

        auto it = textures_.find(*asset);
        if (it != textures_.end()) return &it->second;

        if (failed_.count(*asset)) return nullptr;

        const DekoTexture *texture = load(*asset);
        if (!texture) failed_.insert(*asset);

        return texture;
    }

    const DekoTexture *DekoTextureCache::load(const std::string &asset) {
        const DecodedImage decoded = decodeImage(*assets_, asset);
        if (!decoded.pixels) return nullptr;

        dk::ImageLayout layout;
        dk::ImageLayoutMaker{device_->device}
                .setFormat(DkImageFormat_RGBA8_Unorm)
                .setDimensions(decoded.width, decoded.height)
                .initialize(layout);
        DekoTexture texture;
        texture.memorySize = static_cast<uint32_t>(layout.getSize());
        const std::optional<uint32_t> offset = heap_.allocate(texture.memorySize, layout.getAlignment());
        const std::optional<uint32_t> slot = offset ? slots_.acquire() : std::nullopt;
        if (!slot) {
            if (offset) heap_.release(*offset, texture.memorySize);

            CREACT_LOG_ERROR("creact deko3d: no image memory or descriptor left for \"%s\"", asset.c_str());

            return nullptr;
        }

        texture.memoryOffset = *offset;
        texture.descriptorId = *slot;
        texture.image.initialize(layout, device_->imageMemory, texture.memoryOffset);
        if (!device_->uploadImage(texture.image, decoded.pixels.get(), decoded.byteSize(),
                                  decoded.width, decoded.height)) {
            free(texture);

            return nullptr;
        }

        dk::ImageView view{texture.image};
        device_->imageDescriptors()[texture.descriptorId].initialize(view);

        return &textures_.emplace(asset, texture).first->second;
    }

    void DekoTextureCache::free(DekoTexture &texture) {
        heap_.release(texture.memoryOffset, texture.memorySize);
        slots_.release(texture.descriptorId);
    }

    void DekoTextureCache::invalidate(const std::string &asset) {
        if (device_ && !textures_.empty()) device_->queue.waitIdle();

        if (asset.empty()) {
            for (auto &entry: textures_) free(entry.second);
            textures_.clear();
            failed_.clear();

            return;
        }

        failed_.erase(asset);
        auto it = textures_.find(asset);
        if (it == textures_.end()) return;

        free(it->second);
        textures_.erase(it);
    }
}
