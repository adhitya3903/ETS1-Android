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
};
struct StaticMesh {
    std::vector<float> positions; // xyz
    std::vector<float> normals;   // xyz, zero-filled when absent
    std::vector<float> texcoords; // uv, zero-filled when absent
    std::vector<uint16_t> indices;
    std::vector<StaticMeshSection> sections;
    // Component-local to truck-root transform. PMG geometry defaults to identity;
    // PMD node decoding can populate this without changing renderer ownership.
    std::array<float,16> transform = {1.f,0.f,0.f,0.f, 0.f,1.f,0.f,0.f,
                                      0.f,0.f,1.f,0.f, 0.f,0.f,0.f,1.f};
    void clear() {
        positions.clear(); normals.clear(); texcoords.clear(); indices.clear(); sections.clear();
        transform = {1.f,0.f,0.f,0.f, 0.f,1.f,0.f,0.f,
                     0.f,0.f,1.f,0.f, 0.f,0.f,0.f,1.f};
    }
};
bool loadPmgStaticMesh(const ScsArchive& archive, const std::string& path,
                       StaticMesh& mesh, std::string* error = nullptr);
bool appendStaticMesh(StaticMesh& destination, const StaticMesh& source,
                      std::string* error = nullptr);
}
