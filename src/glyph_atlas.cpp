#include "glyph_atlas.h"

namespace creact {
    namespace {
        DkImageFormat imageFormatOf(AtlasPageKind kind) {
            return kind == AtlasPageKind::Color ? DkImageFormat_RGBA8_Unorm : DkImageFormat_R8_Unorm;
        }

        void makeAtlasLayout(dk::Device device, AtlasPageKind kind, const AtlasPage &page, dk::ImageLayout &layout) {
            const auto side = static_cast<uint32_t>(page.size);
            dk::ImageLayoutMaker{device}.setFormat(imageFormatOf(kind)).setDimensions(side, side).initialize(layout);
        }
    }

    bool DekoGlyphAtlas::attach(dk::Device device, dk::MemBlock imageMemory, DekoTextureCache &memory,
                                DekoImageUploader *uploader) {
        device_ = device;
        imageMemory_ = imageMemory;
        memory_ = &memory;
        uploader_ = uploader;

        return reserveMemory(AtlasPageKind::Alpha, atlasSpecOf(AtlasPageKind::Alpha).initialPage());
    }

    void DekoGlyphAtlas::detach() {
        unloadFonts();
        releaseMemory(AtlasPageKind::Alpha);
        device_ = nullptr;
        imageMemory_ = nullptr;
        memory_ = nullptr;
        uploader_ = nullptr;
    }

    dk::ImageView DekoGlyphAtlas::view(AtlasPageKind kind) {
        return dk::ImageView{pages_[size_t(kind)].image};
    }

    bool DekoGlyphAtlas::reserveMemory(AtlasPageKind kind, const AtlasPage &atlasPage) {
        if (pageOf(kind).offset && pageOf(kind).size == atlasPage.size) return true;

        if (!device_ || !memory_) return false;

        releaseMemory(kind);
        dk::ImageLayout layout;
        makeAtlasLayout(device_, kind, atlasPage, layout);
        ImagePage &page = pages_[size_t(kind)];
        page.bytes = static_cast<uint32_t>(layout.getSize());
        page.size = atlasPage.size;
        page.offset = memory_->reserveImageMemory(page.bytes, layout.getAlignment());

        return page.offset.has_value();
    }

    void DekoGlyphAtlas::releaseMemory(AtlasPageKind kind) {
        ImagePage &page = pages_[size_t(kind)];
        if (page.offset && memory_) memory_->releaseImageMemory(*page.offset, page.bytes);

        page = ImagePage{};
    }

    bool DekoGlyphAtlas::ensureAtlasStorage(AtlasPageKind kind, const AtlasPage &atlasPage) {
        if (!uploader_ || !imageMemory_ || !reserveMemory(kind, atlasPage)) return false;

        dk::ImageLayout layout;
        makeAtlasLayout(device_, kind, atlasPage, layout);
        ImagePage &page = pages_[size_t(kind)];
        page.image.initialize(layout, imageMemory_, *page.offset);
        page.version = ++lastImageVersion_;

        return true;
    }

    bool DekoGlyphAtlas::uploadAtlas(const AtlasUpload &upload) {
        ImagePage &page = pages_[size_t(upload.kind)];
        if (page.version == 0 || !uploader_ || !upload.pixels || upload.page.size <= 0) return false;

        const auto side = static_cast<uint32_t>(upload.page.size);
        const auto bytes = side * side * static_cast<uint32_t>(upload.page.bytesPerPixel);

        return uploader_->uploadImage(page.image, upload.pixels, bytes, side, side);
    }

    void DekoGlyphAtlas::releasePageStorage(AtlasPageKind kind) {
        releaseMemory(kind);
    }
}
