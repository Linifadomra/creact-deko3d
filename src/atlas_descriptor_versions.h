#ifndef CREACT_NX_ATLAS_DESCRIPTOR_VERSIONS_H
#define CREACT_NX_ATLAS_DESCRIPTOR_VERSIONS_H

#include "render/backend/text/glyph_atlas_store.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace creact {
    class AtlasDescriptorVersions {
    public:
        bool needsWrite(AtlasPageKind kind, uint32_t imageVersion) const {
            return imageVersion != 0 && written_[size_t(kind)] != imageVersion;
        }

        void markWritten(AtlasPageKind kind, uint32_t imageVersion) { written_[size_t(kind)] = imageVersion; }

        void reset() { written_ = {}; }

    private:
        std::array<uint32_t, 2> written_{};
    };
}

#endif
