#ifndef CREACT_NX_RENDERER_H
#define CREACT_NX_RENDERER_H

#include "render/backend/renderer.h"

#include <memory>

namespace creact {
    std::unique_ptr<IRendererBackend> createRendererDeko(RendererOptions opts);
}

#endif
