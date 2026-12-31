#include "scs_asset_catalog.h"
#include <algorithm>
#include <cctype>

namespace ets1 {
namespace {
std::string extensionOf(const std::string& path) {
    const size_t slash = path.find_last_of("/\\");
    const size_t dot = path.find_last_of('.');
    if (dot == std::string::npos || (slash != std::string::npos && dot < slash))
        return {};
    std::string ext = path.substr(dot);
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext;
}
}

AssetCatalog buildAssetCatalog(const ScsArchive& archive) {
    AssetCatalog catalog;
    for (const ScsArchive::Entry& entry : archive.entries()) {
        ++catalog.total;
        const std::string ext = extensionOf(entry.name);
        if (ext == ".pmg") ++catalog.modelGeometry;
        else if (ext == ".pmd") ++catalog.modelDescriptors;
        else if (ext == ".pma") ++catalog.animations;
        else if (ext == ".pmc") ++catalog.collisions;
        else if (ext == ".ppd") ++catalog.prefabs;
        else if (ext == ".dds") ++catalog.textures;
        else if (ext == ".tobj") ++catalog.textureRefs;
        else if (ext == ".mat") ++catalog.materials;
        else if (ext == ".sii") ++catalog.definitions;
        else if (ext == ".ogg") ++catalog.audio;
        else ++catalog.other;
    }
    return catalog;
}

} // namespace ets1
