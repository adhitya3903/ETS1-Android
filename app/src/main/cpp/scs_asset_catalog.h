#pragma once
#include "scs_archive.h"
#include <cstddef>
#include <string>

namespace ets1 {

struct AssetCatalog {
    size_t total = 0;
    size_t modelGeometry = 0; // .pmg
    size_t modelDescriptors = 0; // .pmd
    size_t animations = 0;    // .pma
    size_t collisions = 0;    // .pmc
    size_t prefabs = 0;       // .ppd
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
