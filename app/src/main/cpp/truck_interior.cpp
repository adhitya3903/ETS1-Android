#include "truck_interior.h"
#include <algorithm>
#include <cctype>
#include <utility>
#include "scs_archive.h"

namespace ets1 {
std::vector<TruckInteriorPiece> loadTruckInterior(const ScsArchive& archive,
                                                  const std::string& truckModelPath) {
    const auto lower = [](std::string s) {
        std::transform(s.begin(), s.end(), s.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        while (!s.empty() && s.front() == '/') s.erase(s.begin());
        return s;
    };
    std::vector<TruckInteriorPiece> pieces;
    const std::string truck = lower(truckModelPath);
    const size_t slash = truck.find_last_of('/');
    if (slash == std::string::npos) return pieces;
    const std::string folder = truck.substr(0, slash + 1) + "interior/";
    for (const auto& entry : archive.entries()) {
        const std::string name = lower(entry.name);
        if (name.size() <= folder.size() + 4 || name.compare(0, folder.size(), folder) != 0 ||
            name.compare(name.size() - 4, 4, ".pmg") != 0) continue;
        TruckInteriorPiece piece;
        piece.path = entry.name;
        std::string error; // format yang belum didukung (mis. mesh beranimasi) dilewati
        if (loadPmgStaticMesh(archive, entry.name, piece.mesh, &error, true)) pieces.push_back(std::move(piece));
        if (pieces.size() >= 8) break;
    }
    return pieces;
}
} // namespace ets1
