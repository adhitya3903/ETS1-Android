#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace ets1 {

enum class DdsFormat {
    Unknown,
    Dxt1,
    Dxt3,
    Dxt5,
    Rgb24,
    Rgba32,
    Masked
};

struct DdsInfo {
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t mipMapCount = 1;
    uint32_t dataOffset = 128;
    uint64_t dataSize = 0;
    DdsFormat format = DdsFormat::Unknown;
    bool hasAlpha = false;
    uint32_t bytesPerPixel = 0;
    uint32_t masks[4] = {0,0,0,0}; // R,G,B,A
    bool luminance = false;
};

// Parses the legacy 128-byte DDS header. Pixel payload stays in the caller's
// buffer; this function never allocates or decodes texture data.
bool parseDds(const std::vector<uint8_t>& bytes, DdsInfo& info,
              std::string* error = nullptr);

} // namespace ets1
