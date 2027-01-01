#pragma once
#include <string>
#include <vector>
#include "scs_model.h"

namespace ets1 {
struct TruckInteriorPiece {
    std::string path; // path PMG di arsip; PMD dengan nama sama dipakai untuk material
    StaticMesh mesh;
};
// Muat semua model interior milik satu truk (<folder truk>/interior/*.pmg).
// Tidak memakai OpenGL, jadi bisa dipanggil dari lobby maupun (nanti) dari in-game.
std::vector<TruckInteriorPiece> loadTruckInterior(const ScsArchive& archive,
                                                  const std::string& truckModelPath);
} // namespace ets1
