#pragma once
#include <cstdint>
#include <array>
#include <string>
#include <vector>
namespace ets1 {
class ScsArchive;
struct StaticMeshSection {
    uint32_t firstIndex = 0;
    uint32_t indexCount = 0;
    uint32_t pieceIndex = 0;
    uint32_t materialIndex = 0;
};
struct StaticMeshPart {
    std::string name;
    uint32_t firstPiece = 0;
    uint32_t pieceCount = 0;
    uint32_t firstLocator = 0;
    uint32_t locatorCount = 0;
    uint32_t componentPieceBase = 0;
};
struct StaticMeshLocator {
    std::string name;
    std::array<float,3> position{};
    std::array<float,4> rotation{1.f,0.f,0.f,0.f};
    float scale = 1.f;
    std::string hookup;
    uint32_t componentPieceBase = 0;
};
struct StaticMeshBone {
    std::string name;
    std::array<float,16> transform{};
    std::array<float,16> inverseTransform{};
    uint8_t parent = 0xff;
};
struct StaticMesh {
    uint32_t formatVersion = 0;
    std::vector<float> positions; // xyz
    std::vector<float> normals;   // xyz, zero-filled when absent
    std::vector<float> texcoords; // uv, zero-filled when absent
    std::vector<uint16_t> indices;
    std::vector<StaticMeshSection> sections;
    std::vector<StaticMeshPart> parts;
    std::vector<StaticMeshLocator> locators;
    std::vector<StaticMeshBone> bones;
    // Component-local to truck-root transform. PMG locator transforms populate
    // detached components while renderer ownership remains independent.
    std::array<float,16> transform = {1.f,0.f,0.f,0.f, 0.f,1.f,0.f,0.f,
                                      0.f,0.f,1.f,0.f, 0.f,0.f,0.f,1.f};
    void clear() {
        formatVersion=0;
        positions.clear(); normals.clear(); texcoords.clear(); indices.clear(); sections.clear();
        parts.clear(); locators.clear(); bones.clear();
        transform = {1.f,0.f,0.f,0.f, 0.f,1.f,0.f,0.f,
                     0.f,0.f,1.f,0.f, 0.f,0.f,0.f,1.f};
    }
};
bool loadPmgStaticMesh(const ScsArchive& archive, const std::string& path,
                       StaticMesh& mesh, std::string* error = nullptr, bool includeSkinned=false);
bool extractStaticMeshPart(const StaticMesh& source, const std::string& partName,
                           StaticMesh& out, std::string* error = nullptr);
void setMeshTransformFromLocator(StaticMesh& mesh, const StaticMeshLocator& locator);
bool applyPartVisibility(StaticMesh& mesh, uint32_t componentPieceBase,
                         const std::vector<bool>& partVisibility,
                         std::string* error = nullptr);
bool appendStaticMesh(StaticMesh& destination, const StaticMesh& source,
                      std::string* error = nullptr);
}
