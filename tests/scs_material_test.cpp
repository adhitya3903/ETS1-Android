#include "scs_material.h"
#include <iostream>
#include <string>
#include <vector>

static void put32(std::vector<uint8_t>& bytes, size_t pos, uint32_t value) {
    for (int i = 0; i < 4; ++i) {
        bytes[pos + static_cast<size_t>(i)] = uint8_t(value >> (i * 8));
    }
}

int main() {
    std::vector<uint8_t> pmd(128, 0);
    put32(pmd, 0, 4);
    const std::string first = "/automat/a2/e7ac1b.mat";
    const std::string second = "/automat/95/844d7d.mat";
    size_t pos = 60;
    for (char ch : first) {
        pmd[pos++] = uint8_t(ch);
    }
    pmd[pos++] = 0;
    for (char ch : second) {
        pmd[pos++] = uint8_t(ch);
    }
    pmd[pos++] = 0;

    ets1::PmdMaterialReferences refs;
    std::string error;
    if (!ets1::parsePmdMaterialReferences(pmd, refs, &error) ||
        refs.version != 4 || refs.materials.size() != 2) {
        std::cerr << "PMD test failed: " << error << '\n';
        return 1;
    }

    const std::string matText =
        "material : \"test\" { texture : \"base\" { source : "
        "\"/vehicle/truck/test/base.tobj\" } texture : \"normal\" "
        "{ source : \"/vehicle/truck/test/normal.tobj\" } }";
    const std::vector<uint8_t> mat(matText.begin(), matText.end());
    std::vector<std::string> tobjs;
    if (!ets1::parseMatTextureReferences(mat, tobjs, &error) ||
        tobjs.size() != 2 || tobjs[0] != "/vehicle/truck/test/base.tobj") {
        std::cerr << "MAT test failed: " << error << '\n';
        return 1;
    }

    const std::string texture = "/vehicle/truck/scania_rcab/color.dds";
    std::vector<uint8_t> tobj(48 + texture.size(), 0);
    put32(tobj, 0, 0x70B10A01u);
    put32(tobj, 44, uint32_t(texture.size()));
    for (size_t i = 0; i < texture.size(); ++i) {
        tobj[48 + i] = uint8_t(texture[i]);
    }

    std::string parsed;
    if (!ets1::parseTobjTexturePath(tobj, parsed, &error) || parsed != texture) {
        std::cerr << "TOBJ test failed: " << error << '\n';
        return 1;
    }
    put32(tobj, 44, 0xffffffffu);
    if (ets1::parseTobjTexturePath(tobj, parsed, nullptr)) {
        std::cerr << "TOBJ bounds test failed\n";
        return 1;
    }

    const std::string unquoted = "texture_path /vehicle/truck/test/cabin.tobj";
    const std::vector<uint8_t> unquotedBytes(unquoted.begin(), unquoted.end());
    if (!ets1::parseMatTextureReferences(unquotedBytes, tobjs, &error) ||
        tobjs.size() != 1 || tobjs[0] != "/vehicle/truck/test/cabin.tobj") {
        std::cerr << "MAT unquoted path test failed: " << error << '\n';
        return 1;
    }

    const std::string bad = "source : \"../../escape.tobj\"";
    const std::vector<uint8_t> invalid(bad.begin(), bad.end());
    if (ets1::parseMatTextureReferences(invalid, tobjs, nullptr)) {
        std::cerr << "MAT traversal test failed\n";
        return 1;
    }

    std::cout << "PMD, MAT and TOBJ reference tests passed\n";
    return 0;
}
