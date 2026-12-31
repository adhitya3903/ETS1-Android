#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace ets1 {
struct PmdMaterialReferences { uint32_t version = 0; std::vector<std::string> materials; };
bool parsePmdMaterialReferences(const std::vector<uint8_t>& bytes, PmdMaterialReferences& out, std::string* error = nullptr);
bool parseMatTextureReferences(const std::vector<uint8_t>& bytes, std::vector<std::string>& textureObjects, std::string* error = nullptr);
bool parseTobjTexturePath(const std::vector<uint8_t>& bytes, std::string& texturePath, std::string* error = nullptr);
} // namespace ets1
