#include "dds_asset_loader.h"
#include "dds_decode.h"

namespace ets1 {
namespace {
void setError(std::string* error, const std::string& message) {
    if (error) *error = message;
}
}

bool loadDdsRgba8(const ScsArchive& archive, const std::string& archivePath,
                  DecodedTexture& texture, std::string* error) {
    texture = DecodedTexture{};
    std::vector<uint8_t> bytes;
    std::string detail;
    if (!archive.readFile(archivePath, bytes, &detail)) {
        setError(error, "Cannot read DDS entry '" + archivePath + "': " + detail);
        return false;
    }
    if (!parseDds(bytes, texture.info, &detail)) {
        setError(error, "Invalid DDS entry '" + archivePath + "': " + detail);
        return false;
    }
    if (!decodeDdsRgba8(bytes, texture.info, texture.rgba, &detail)) {
        texture = DecodedTexture{};
        setError(error, "Cannot decode DDS entry '" + archivePath + "': " + detail);
        return false;
    }
    return true;
}

} // namespace ets1
