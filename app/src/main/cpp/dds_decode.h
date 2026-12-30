#pragma once
#include "dds_texture.h"
#include <cstdint>
#include <string>
#include <vector>

namespace ets1 {

// Decodes the top mip level to tightly packed RGBA8 pixels.
// Returns false for unsupported formats or malformed/truncated payloads.
bool decodeDdsRgba8(const std::vector<uint8_t>& bytes, const DdsInfo& info,
                    std::vector<uint8_t>& rgba,
                    std::string* error = nullptr);

} // namespace ets1
