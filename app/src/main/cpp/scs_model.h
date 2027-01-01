#pragma once
#include <cstdint>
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
    void clear() { positions.clear(); normals.clear(); texcoords.clear(); indices.clear(); sections.clear(); }
};
bool loadPmgStaticMesh(const ScsArchive& archive, const std::string& path,
                       StaticMesh& mesh, std::string* error = nullptr);
bool appendStaticMesh(StaticMesh& destination, const StaticMesh& source,
                      std::string* error = nullptr);
}
