#include "dds_texture.h"
#include <limits>

namespace ets1 {
namespace {
uint32_t read32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}
void fail(std::string* error, const char* message) {
    if (error) *error = message;
}
bool addLevelSize(DdsFormat format, uint32_t width, uint32_t height,
                  uint32_t bytesPerPixel, uint64_t& total) {
    uint64_t level = 0;
    if (format == DdsFormat::Dxt1 || format == DdsFormat::Dxt3 ||
        format == DdsFormat::Dxt5) {
        const uint64_t blocksWide = (static_cast<uint64_t>(width) + 3) / 4;
        const uint64_t blocksHigh = (static_cast<uint64_t>(height) + 3) / 4;
        const uint64_t blockBytes = format == DdsFormat::Dxt1 ? 8 : 16;
        level = blocksWide * blocksHigh * blockBytes;
    } else if (format == DdsFormat::Rgb24) {
        level = static_cast<uint64_t>(width) * height * 3;
    } else if (format == DdsFormat::Masked) {
        level = static_cast<uint64_t>(width) * height * bytesPerPixel;
    } else if (format == DdsFormat::Rgba32) {
        level = static_cast<uint64_t>(width) * height * 4;
    } else {
        return false;
    }
    if (level > std::numeric_limits<uint64_t>::max() - total) return false;
    total += level;
    return true;
}
}

bool parseDds(const std::vector<uint8_t>& bytes, DdsInfo& info,
              std::string* error) {
    info = DdsInfo{};
    if (bytes.size() < 128) {
        fail(error, "DDS file is shorter than its 128-byte header");
        return false;
    }
    if (read32(bytes.data()) != 0x20534444u || read32(bytes.data() + 4) != 124u ||
        read32(bytes.data() + 76) != 32u) {
        fail(error, "Invalid legacy DDS header");
        return false;
    }

    const uint32_t height = read32(bytes.data() + 12);
    const uint32_t width = read32(bytes.data() + 16);
    const uint32_t mipCountRaw = read32(bytes.data() + 28);
    const uint32_t pixelFlags = read32(bytes.data() + 80);
    const uint32_t fourCC = read32(bytes.data() + 84);
    const uint32_t rgbBits = read32(bytes.data() + 88);
    const uint32_t rMask = read32(bytes.data() + 92);
    const uint32_t gMask = read32(bytes.data() + 96);
    const uint32_t bMask = read32(bytes.data() + 100);
    const uint32_t aMask = read32(bytes.data() + 104);

    if (width == 0 || height == 0 || width > 16384 || height > 16384) {
        fail(error, "DDS dimensions are invalid or exceed the safety limit");
        return false;
    }

    DdsFormat format = DdsFormat::Unknown;
    bool alpha = false;
    if ((pixelFlags & 0x4u) != 0) {
        if (fourCC == 0x31545844u) format = DdsFormat::Dxt1;
        else if (fourCC == 0x33545844u) { format = DdsFormat::Dxt3; alpha = true; }
        else if (fourCC == 0x35545844u) { format = DdsFormat::Dxt5; alpha = true; }
        else {
            fail(error, "DDS FourCC is unsupported (DX10 and other codecs are not handled)");
            return false;
        }
    } else if ((pixelFlags & 0x40u) != 0 && rgbBits == 24 &&
               rMask == 0x00ff0000u && gMask == 0x0000ff00u &&
               bMask == 0x000000ffu && aMask == 0) {
        format = DdsFormat::Rgb24;
    } else if ((pixelFlags & 0x40u) != 0 && rgbBits == 32 &&
               rMask == 0x00ff0000u && gMask == 0x0000ff00u &&
               bMask == 0x000000ffu && aMask == 0xff000000u) {
        format = DdsFormat::Rgba32;
        alpha = true;
    } else if ((pixelFlags & 0x20042u) != 0 &&
               (rgbBits == 8 || rgbBits == 16 || rgbBits == 24 || rgbBits == 32) &&
               (rMask | gMask | bMask | aMask) != 0) {
        format = DdsFormat::Masked;
        info.bytesPerPixel = rgbBits / 8;
        info.luminance = (pixelFlags & 0x20000u) != 0;
        info.masks[0] = rMask; info.masks[1] = gMask; info.masks[2] = bMask;
        info.masks[3] = (pixelFlags & 0x3u) != 0 ? aMask : 0;
        alpha = info.masks[3] != 0;
    } else {
        fail(error, "DDS pixel layout is unsupported");
        return false;
    }

    const uint32_t mipCount = mipCountRaw == 0 ? 1 : mipCountRaw;
    if (mipCount > 16) {
        fail(error, "DDS mipmap count exceeds the safety limit");
        return false;
    }
    uint64_t payloadSize = 0;
    uint32_t levelWidth = width;
    uint32_t levelHeight = height;
    for (uint32_t level = 0; level < mipCount; ++level) {
        if (!addLevelSize(format, levelWidth, levelHeight, info.bytesPerPixel, payloadSize)) {
            fail(error, "Unable to calculate DDS payload size");
            return false;
        }
        levelWidth = levelWidth > 1 ? levelWidth / 2 : 1;
        levelHeight = levelHeight > 1 ? levelHeight / 2 : 1;
    }
    if (payloadSize > bytes.size() - 128) {
        fail(error, "DDS pixel payload is truncated");
        return false;
    }

    info.width = width;
    info.height = height;
    info.mipMapCount = mipCount;
    info.dataSize = payloadSize;
    info.format = format;
    info.hasAlpha = alpha;
    return true;
}

} // namespace ets1
