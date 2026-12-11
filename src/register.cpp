#include "creact_nx/creact_nx.h"

#include "renderer.h"

void creact_nx_register(void) {
    creact::registerExternalRendererBackend(creact::createRendererDeko);
}
