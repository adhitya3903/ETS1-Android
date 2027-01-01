#pragma once
#include <cstdint>
#include <array>
#include <string>
#include <vector>
namespace ets1 {
struct PmdPartAttribute {
    std::string name;
    uint32_t type = 0;
    uint32_t valueBits = 0;
    int32_t intValue = 0;
    float floatValue = 0.f;
};
struct PmdVariantPart {
    std::vector<PmdPartAttribute> attributes;
    bool visible = true;
};
struct PmdVariant {
    std::string name;
    std::vector<PmdVariantPart> parts;
};
struct PmdMaterialReferences {
    uint32_t version = 0;
    uint32_t descriptorCount = 0;
    uint32_t materialTableOffset = 0;
    uint32_t materialDataOffset = 0;
    uint32_t lookCount = 0;
    uint32_t variantCount = 0;
    uint32_t partCount = 0;
    uint32_t materialsPerLook = 0;
    std::array<uint32_t,12> headerFields{};
    std::vector<std::string> lookNames;
    std::vector<std::string> variantNames;
    std::vector<std::vector<std::string>> materialsByLook;
    std::vector<PmdVariant> variants;
    std::vector<std::string> materials;
};
bool parsePmdMaterialReferences(const std::vector<uint8_t>& bytes, PmdMaterialReferences& out, std::string* error = nullptr);
bool parseMatTextureReferences(const std::vector<uint8_t>& bytes, std::vector<std::string>& textureObjects, std::string* error = nullptr);
bool parseTobjTexturePath(const std::vector<uint8_t>& bytes, std::string& texturePath, std::string* error = nullptr);
} // namespace ets1
