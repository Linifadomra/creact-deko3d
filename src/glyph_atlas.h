#ifndef CREACT_NX_GLYPH_ATLAS_H
#define CREACT_NX_GLYPH_ATLAS_H

#include "gpu_memory.h"
#include "texture_cache.h"
#include "render/backend/text/font_atlas.h"

#include <array>
#include <optional>

namespace creact {
    constexpr uint32_t atlasDescriptorId(AtlasPageKind kind) {
        return kind == AtlasPageKind::Color ? kDekoColorAtlasDescriptorId : kDekoAtlasDescriptorId;
    }

    class DekoGlyphAtlas final : public FontAtlas {
    public:
        bool attach(dk::Device device, dk::MemBlock imageMemory, DekoTextureCache &memory, DekoImageUploader *uploader);

        void detach();

        bool imageReady(AtlasPageKind kind) const { return imageVersion(kind) != 0; }

        uint32_t imageVersion(AtlasPageKind kind) const { return pageOf(kind).version; }

        dk::ImageView view(AtlasPageKind kind);

    protected:
        bool ensureAtlasStorage(AtlasPageKind kind, const AtlasPage &page) override;

        bool uploadAtlas(const AtlasUpload &upload) override;

        void releasePageStorage(AtlasPageKind kind) override;

    private:
        struct ImagePage {
            dk::Image image;
            std::optional<uint32_t> offset;
            uint32_t bytes = 0;
            int size = 0;
            uint32_t version = 0;
        };

        const ImagePage &pageOf(AtlasPageKind kind) const { return pages_[size_t(kind)]; }

        bool reserveMemory(AtlasPageKind kind, const AtlasPage &page);

        void releaseMemory(AtlasPageKind kind);

        dk::Device device_ = nullptr;
        dk::MemBlock imageMemory_ = nullptr;
        DekoTextureCache *memory_ = nullptr;
        DekoImageUploader *uploader_ = nullptr;
        std::array<ImagePage, 2> pages_;
        uint32_t lastImageVersion_ = 0;
    };
}

#endif
