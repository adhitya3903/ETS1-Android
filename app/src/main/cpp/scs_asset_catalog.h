#pragma once
#include "scs_archive.h"
#include <cstddef>
#include <string>

namespace ets1 {

struct AssetCatalog {
    size_t total = 0;
    size_t models = 0;       // .pmg, .pmd
    size_t textures = 0;     // .dds
    size_t textureRefs = 0;  // .tobj
    size_t materials = 0;    // .mat
    size_t definitions = 0;  // .sii
    size_t audio = 0;        // .ogg
    size_t other = 0;
};

// Builds a lightweight catalog from archive metadata only; no asset payloads
// are loaded into memory.
AssetCatalog buildAssetCatalog(const ScsArchive& archive);

} // namespace ets1
