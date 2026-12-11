#include "glyph_atlas.h"

namespace creact {
    namespace {
        void makeAtlasLayout(dk::Device device, dk::ImageLayout &layout) {
            dk::ImageLayoutMaker{device}
                    .setFormat(DkImageFormat_R8_Unorm)
                    .setDimensions(FontAtlas::kAtlasSize, FontAtlas::kAtlasSize)
                    .initialize(layout);
        }
    }

    uint32_t DekoGlyphAtlas::requiredMemory(dk::Device device, uint32_t *alignmentOut) {
        dk::ImageLayout layout;
        makeAtlasLayout(device, layout);
        if (alignmentOut) *alignmentOut = layout.getAlignment();

        return static_cast<uint32_t>(layout.getSize());
    }

    void DekoGlyphAtlas::attach(dk::Device device,
                                dk::MemBlock imageMemory,
                                uint32_t imageOffset,
                                DekoImageUploader *uploader) {
        device_ = device;
        imageMemory_ = imageMemory;
        imageOffset_ = imageOffset;
        uploader_ = uploader;
    }

    void DekoGlyphAtlas::detach() {
        unloadFonts();
        device_ = nullptr;
        imageMemory_ = nullptr;
        imageOffset_ = 0;
        uploader_ = nullptr;
    }

    dk::ImageView DekoGlyphAtlas::view() {
        return dk::ImageView{image_};
    }

    bool DekoGlyphAtlas::ensureAtlasStorage() {
        if (imageReady_) return true;

        if (!device_ || !imageMemory_ || !uploader_) return false;

        dk::ImageLayout layout;
        makeAtlasLayout(device_, layout);
        image_.initialize(layout, imageMemory_, imageOffset_);
        imageReady_ = true;

        return true;
    }

    bool DekoGlyphAtlas::uploadAtlas(const AtlasUpload &upload) {
        if (!imageReady_ || !uploader_ || !upload.pixels || upload.size <= 0) return false;

        const auto side = static_cast<uint32_t>(upload.size);

        return uploader_->uploadImage(image_, upload.pixels, side * side, side, side);
    }

    void DekoGlyphAtlas::releaseAtlasStorage() {
        imageReady_ = false;
    }
}
