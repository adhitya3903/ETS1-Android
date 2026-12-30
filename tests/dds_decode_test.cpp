#include "dds_decode.h"
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

namespace {
void put32(std::vector<uint8_t>& b, size_t at, uint32_t v) {
    for (unsigned i = 0; i < 4; ++i) b[at + i] = static_cast<uint8_t>(v >> (i * 8));
}
std::vector<uint8_t> header(uint32_t width, uint32_t height, uint32_t flags,
                            uint32_t fourcc, uint32_t bits,
                            uint32_t r, uint32_t g, uint32_t blue, uint32_t alpha) {
    std::vector<uint8_t> b(128, 0);
    put32(b, 0, 0x20534444u); put32(b, 4, 124);
    put32(b, 12, height); put32(b, 16, width);
    put32(b, 28, 1); put32(b, 76, 32);
    put32(b, 80, flags); put32(b, 84, fourcc); put32(b, 88, bits);
    put32(b, 92, r); put32(b, 96, g); put32(b, 100, blue); put32(b, 104, alpha);
    return b;
}
bool check(bool ok, const char* message) {
    if (!ok) std::cerr << "FAIL: " << message << '\n';
    return ok;
}
bool decode(const std::vector<uint8_t>& bytes, ets1::DdsFormat expected,
            std::vector<uint8_t>& rgba) {
    ets1::DdsInfo info; std::string error;
    if (!ets1::parseDds(bytes, info, &error)) {
        std::cerr << "parseDds: " << error << '\n'; return false;
    }
    if (info.format != expected) return false;
    if (!ets1::decodeDdsRgba8(bytes, info, rgba, &error)) {
        std::cerr << "decodeDdsRgba8: " << error << '\n'; return false;
    }
    return true;
}
}
int main() {
    bool ok = true;
    // DXT1: one red 4x4 block (RGB565 red, every texel selects color 0).
    auto dxt1 = header(4, 4, 0x4, 0x31545844u, 0, 0, 0, 0, 0);
    dxt1.resize(136, 0); dxt1[128] = 0x00; dxt1[129] = 0xf8;
    dxt1[130] = 0xe0; dxt1[131] = 0x07;
    std::vector<uint8_t> rgba;
    ok &= check(decode(dxt1, ets1::DdsFormat::Dxt1, rgba), "DXT1 decodes");
    ok &= check(rgba.size() == 64 && rgba[0] == 255 && rgba[1] == 0 &&
                rgba[2] == 0 && rgba[3] == 255, "DXT1 red pixel");

    // DXT3: opaque alpha nibbles and red color block.
    auto dxt3 = header(4, 4, 0x4, 0x33545844u, 0, 0, 0, 0, 0);
    dxt3.resize(144, 0xff); dxt3[136] = 0x00; dxt3[137] = 0xf8;
    dxt3[138] = 0xe0; dxt3[139] = 0x07;\n    dxt3[140] = 0; dxt3[141] = 0; dxt3[142] = 0; dxt3[143] = 0;
    ok &= check(decode(dxt3, ets1::DdsFormat::Dxt3, rgba), "DXT3 decodes");
    ok &= check(rgba.size() == 64 && rgba[0] == 255 && rgba[3] == 255,
                "DXT3 opaque red pixel");

    // DXT5: alpha endpoint 255, all alpha indices zero; red color block.
    auto dxt5 = header(4, 4, 0x4, 0x35545844u, 0, 0, 0, 0, 0);
    dxt5.resize(144, 0); dxt5[128] = 255;
    dxt5[136] = 0x00; dxt5[137] = 0xf8;
    dxt5[138] = 0xe0; dxt5[139] = 0x07;
    ok &= check(decode(dxt5, ets1::DdsFormat::Dxt5, rgba), "DXT5 decodes");
    ok &= check(rgba.size() == 64 && rgba[0] == 255 && rgba[3] == 255,
                "DXT5 opaque red pixel");

    // Legacy 24-bit DDS uses BGR byte order per its channel masks.
    auto rgb = header(1, 1, 0x40, 0, 24, 0x00ff0000u, 0x0000ff00u,
                      0x000000ffu, 0);
    rgb.insert(rgb.end(), {0x33, 0x22, 0x11});
    ok &= check(decode(rgb, ets1::DdsFormat::Rgb24, rgba), "RGB24 decodes");
    ok &= check(rgba.size() == 4 && rgba[0] == 0x11 && rgba[1] == 0x22 &&
                rgba[2] == 0x33 && rgba[3] == 255, "RGB24 BGR-to-RGBA conversion");

    auto truncated = dxt1; truncated.pop_back();
    ets1::DdsInfo info; std::string error;
    ok &= check(!ets1::parseDds(truncated, info, &error), "truncated DDS rejected");
    if (ok) std::cout << "DDS decoder tests passed\n";
    return ok ? 0 : 1;
}
