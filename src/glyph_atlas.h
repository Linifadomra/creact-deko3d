#ifndef CREACT_NX_GLYPH_ATLAS_H
#define CREACT_NX_GLYPH_ATLAS_H

#include "common.h"
#include "render/backend/text/font_atlas.h"

namespace creact {
    class DekoGlyphAtlas final : public FontAtlas {
    public:
        void attach(dk::Device device,
                    dk::MemBlock imageMemory,
                    uint32_t imageOffset,
                    DekoImageUploader *uploader);

        void detach();

        bool imageReady() const { return imageReady_; }

        dk::ImageView view();

        static uint32_t requiredMemory(dk::Device device, uint32_t *alignmentOut);

    protected:
        bool ensureAtlasStorage() override;

        bool uploadAtlas(const AtlasUpload &upload) override;

        void releaseAtlasStorage() override;

    private:
        dk::Device device_ = nullptr;
        dk::MemBlock imageMemory_ = nullptr;
        uint32_t imageOffset_ = 0;
        DekoImageUploader *uploader_ = nullptr;
        dk::Image image_;
        bool imageReady_ = false;
    };
}

#endif
