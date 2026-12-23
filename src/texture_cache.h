#ifndef CREACT_NX_TEXTURE_CACHE_H
#define CREACT_NX_TEXTURE_CACHE_H

#include "creact/assets.hpp"
#include "device.h"
#include "image_heap.h"
#include "render/backend/texture_tokens.h"

#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

namespace creact {
    struct DekoTexture {
        dk::Image image;
        uint32_t descriptorId = 0;
        uint32_t memoryOffset = 0;
        uint32_t memorySize = 0;
    };

    class DekoTextureCache {
    public:
        DekoTextureCache();

        void attach(DekoDevice *device, IAssetSource *assets);

        void reset();

        std::optional<uint32_t> reserveImageMemory(uint32_t bytes, uint32_t alignment);

        void releaseImageMemory(uint32_t offset, uint32_t bytes) { heap_.release(offset, bytes); }

        void *tokenFor(std::string_view asset) { return tokens_.tokenFor(asset); }

        const DekoTexture *resolve(void *token);

        void invalidate(const std::string &asset);

    private:
        const DekoTexture *load(const std::string &asset);

        void free(DekoTexture &texture);

        DekoDevice *device_ = nullptr;
        IAssetSource *assets_ = nullptr;
        ImageHeap heap_;
        DescriptorSlots slots_;
        TextureTokens tokens_;
        std::unordered_map<std::string, DekoTexture> textures_;
        std::unordered_set<std::string> failed_;
    };
}

#endif
