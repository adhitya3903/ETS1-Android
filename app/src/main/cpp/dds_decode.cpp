#include "dds_decode.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace ets1 {
namespace {

uint16_t read16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0] | (static_cast<uint16_t>(p[1]) << 8));
}
uint32_t read32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}
void setError(std::string* error, const char* message) {
    if (error) *error = message;
}
uint8_t expand5(unsigned v) { return static_cast<uint8_t>((v << 3) | (v >> 2)); }
uint8_t expand6(unsigned v) { return static_cast<uint8_t>((v << 2) | (v >> 4)); }

struct Color { uint8_t r, g, b, a; };

Color color565(uint16_t c) {
    return {expand5((c >> 11) & 31), expand6((c >> 5) & 63),
            expand5(c & 31), 255};
}
Color mix(Color a, Color b, unsigned wa, unsigned wb, unsigned divisor) {
    return {static_cast<uint8_t>((a.r * wa + b.r * wb) / divisor),
            static_cast<uint8_t>((a.g * wa + b.g * wb) / divisor),
            static_cast<uint8_t>((a.b * wa + b.b * wb) / divisor), 255};
}
void writePixel(std::vector<uint8_t>& out, uint32_t width, uint32_t height,
                uint32_t x, uint32_t y, Color c) {
    if (x >= width || y >= height) return;
    const size_t i = (static_cast<size_t>(y) * width + x) * 4;
    out[i] = c.r; out[i + 1] = c.g; out[i + 2] = c.b; out[i + 3] = c.a;
}
void decodeColorBlock(const uint8_t* block, bool allowTransparent,
                      Color colors[4], uint32_t& indices) {
    const uint16_t c0 = read16(block);
    const uint16_t c1 = read16(block + 2);
    colors[0] = color565(c0);
    colors[1] = color565(c1);
    if (c0 > c1 || !allowTransparent) {
        colors[2] = mix(colors[0], colors[1], 2, 1, 3);
        colors[3] = mix(colors[0], colors[1], 1, 2, 3);
    } else {
        colors[2] = mix(colors[0], colors[1], 1, 1, 2);
        colors[3] = {0, 0, 0, 0};
    }
    indices = read32(block + 4);
}
void decodeDxt1Block(const uint8_t* block, std::vector<uint8_t>& out,
                     uint32_t width, uint32_t height, uint32_t bx, uint32_t by) {
    Color colors[4]; uint32_t indices = 0;
    decodeColorBlock(block, true, colors, indices);
    for (uint32_t py = 0; py < 4; ++py) for (uint32_t px = 0; px < 4; ++px) {
        const unsigned index = indices & 3u; indices >>= 2;
        writePixel(out, width, height, bx * 4 + px, by * 4 + py, colors[index]);
    }
}
void decodeDxt3Block(const uint8_t* block, std::vector<uint8_t>& out,
                     uint32_t width, uint32_t height, uint32_t bx, uint32_t by) {
    Color colors[4]; uint32_t indices = 0;
    decodeColorBlock(block + 8, false, colors, indices);
    uint64_t alpha = 0;
    for (unsigned i = 0; i < 8; ++i) alpha |= static_cast<uint64_t>(block[i]) << (i * 8);
    for (uint32_t py = 0; py < 4; ++py) for (uint32_t px = 0; px < 4; ++px) {
        const unsigned pixel = py * 4 + px;
        Color c = colors[indices & 3u]; indices >>= 2;
        c.a = static_cast<uint8_t>(((alpha >> (pixel * 4)) & 15u) * 17u);
        writePixel(out, width, height, bx * 4 + px, by * 4 + py, c);
    }
}
void decodeDxt5Block(const uint8_t* block, std::vector<uint8_t>& out,
                     uint32_t width, uint32_t height, uint32_t bx, uint32_t by) {
    Color colors[4]; uint32_t indices = 0;
    decodeColorBlock(block + 8, false, colors, indices);
    uint8_t alphaTable[8] = {block[0], block[1]};
    if (alphaTable[0] > alphaTable[1]) {
        for (unsigned i = 1; i <= 6; ++i)
            alphaTable[i + 1] = static_cast<uint8_t>(((7 - i) * alphaTable[0] + i * alphaTable[1]) / 7);
    } else {
        for (unsigned i = 1; i <= 4; ++i)
            alphaTable[i + 1] = static_cast<uint8_t>(((5 - i) * alphaTable[0] + i * alphaTable[1]) / 5);
        alphaTable[6] = 0; alphaTable[7] = 255;
    }
    uint64_t alphaBits = 0;
    for (unsigned i = 0; i < 6; ++i) alphaBits |= static_cast<uint64_t>(block[2 + i]) << (i * 8);
    for (uint32_t py = 0; py < 4; ++py) for (uint32_t px = 0; px < 4; ++px) {
        const unsigned pixel = py * 4 + px;
        Color c = colors[indices & 3u]; indices >>= 2;
        c.a = alphaTable[(alphaBits >> (pixel * 3)) & 7u];
        writePixel(out, width, height, bx * 4 + px, by * 4 + py, c);
    }
}

} // namespace

bool decodeDdsRgba8(const std::vector<uint8_t>& bytes, const DdsInfo& info,
                    std::vector<uint8_t>& rgba, std::string* error) {
    rgba.clear();
    if (info.width == 0 || info.height == 0 || info.width > 16384 || info.height > 16384 ||
        info.dataOffset > bytes.size()) {
        setError(error, "Invalid DDS dimensions or data offset");
        return false;
    }
    const uint64_t pixelCount = static_cast<uint64_t>(info.width) * info.height;
    if (pixelCount > (static_cast<uint64_t>(256) * 1024 * 1024) / 4) {
        setError(error, "Decoded texture exceeds 256 MiB safety limit");
        return false;
    }
    const uint64_t outputBytes = pixelCount * 4;
    if (outputBytes > static_cast<uint64_t>(bytes.max_size())) {
        setError(error, "Decoded texture is too large");
        return false;
    }
    const size_t offset = info.dataOffset;
    const size_t available = bytes.size() - offset;
    rgba.assign(static_cast<size_t>(outputBytes), 0);

    if (info.format == DdsFormat::Rgb24 || info.format == DdsFormat::Rgba32) {
        const size_t sourceBpp = info.format == DdsFormat::Rgb24 ? 3 : 4;
        if (pixelCount > available / sourceBpp) {
            rgba.clear(); setError(error, "Uncompressed DDS payload is truncated"); return false;
        }
        for (size_t i = 0; i < static_cast<size_t>(pixelCount); ++i) {
            const size_t src = offset + i * sourceBpp;
            const size_t dst = i * 4;
            // The supported legacy masks describe BGRA byte order.
            rgba[dst] = bytes[src + 2];
            rgba[dst + 1] = bytes[src + 1];
            rgba[dst + 2] = bytes[src];
            rgba[dst + 3] = sourceBpp == 4 ? bytes[src + 3] : 255;
        }
        return true;
    }

    if (info.format == DdsFormat::Masked) {
        const size_t bpp = info.bytesPerPixel;
        if (bpp == 0 || bpp > 4 || pixelCount > available / bpp) {
            rgba.clear(); setError(error, "Masked DDS payload is truncated"); return false;
        }
        const auto channel = [](uint32_t pixel, uint32_t mask, uint8_t fallback) -> uint8_t {
            if (mask == 0) return fallback;
            unsigned shift = 0;
            while (((mask >> shift) & 1u) == 0) ++shift;
            const uint64_t max = mask >> shift;
            return static_cast<uint8_t>(static_cast<uint64_t>((pixel & mask) >> shift) * 255u / max);
        };
        for (size_t i = 0; i < static_cast<size_t>(pixelCount); ++i) {
            uint32_t pixel = 0;
            for (size_t b = 0; b < bpp; ++b) pixel |= static_cast<uint32_t>(bytes[offset + i * bpp + b]) << (8 * b);
            const uint8_t r = channel(pixel, info.masks[0], 0);
            rgba[i * 4] = r;
            rgba[i * 4 + 1] = info.luminance ? r : channel(pixel, info.masks[1], 0);
            rgba[i * 4 + 2] = info.luminance ? r : channel(pixel, info.masks[2], 0);
            rgba[i * 4 + 3] = channel(pixel, info.masks[3], 255);
        }
        return true;
    }

    if (info.format != DdsFormat::Dxt1 && info.format != DdsFormat::Dxt3 &&
        info.format != DdsFormat::Dxt5) {
        rgba.clear(); setError(error, "DDS format cannot be decoded"); return false;
    }
    const uint32_t blocksWide = (info.width + 3) / 4;
    const uint32_t blocksHigh = (info.height + 3) / 4;
    const size_t blockBytes = info.format == DdsFormat::Dxt1 ? 8 : 16;
    const uint64_t required = static_cast<uint64_t>(blocksWide) * blocksHigh * blockBytes;
    if (required > available) {
        rgba.clear(); setError(error, "Compressed DDS payload is truncated"); return false;
    }
    const uint8_t* block = bytes.data() + offset;
    for (uint32_t by = 0; by < blocksHigh; ++by) {
        for (uint32_t bx = 0; bx < blocksWide; ++bx, block += blockBytes) {
            if (info.format == DdsFormat::Dxt1)
                decodeDxt1Block(block, rgba, info.width, info.height, bx, by);
            else if (info.format == DdsFormat::Dxt3)
                decodeDxt3Block(block, rgba, info.width, info.height, bx, by);
            else
                decodeDxt5Block(block, rgba, info.width, info.height, bx, by);
        }
    }
    return true;
}

} // namespace ets1
