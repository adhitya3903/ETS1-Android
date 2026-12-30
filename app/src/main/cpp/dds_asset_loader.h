#pragma once

#include "scs_archive.h"
#include "dds_texture.h"
#include <cstdint>
#include <string>
#include <vector>

namespace ets1 {

struct DecodedTexture {
    DdsInfo info;
    std::vector<uint8_t> rgba;
};

// Reads one DDS entry from the mounted SCS archive and decodes its top mip
// into RGBA8. The archive payload and decoded pixels are released by the caller.
bool loadDdsRgba8(const ScsArchive& archive, const std::string& archivePath,
                  DecodedTexture& texture, std::string* error = nullptr);

} // namespace ets1
