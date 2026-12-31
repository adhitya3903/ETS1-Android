#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace ets1 {
class ScsArchive;
struct StaticMesh {
    std::vector<float> positions; // xyz
    std::vector<float> normals;   // xyz, zero-filled when absent
    std::vector<float> texcoords; // uv, zero-filled when absent
    std::vector<uint16_t> indices;
    void clear() { positions.clear(); normals.clear(); texcoords.clear(); indices.clear(); }
};
bool loadPmgStaticMesh(const ScsArchive& archive, const std::string& path,
                       StaticMesh& mesh, std::string* error = nullptr);
}
