#include "scs_archive.h"
#include <algorithm>
#include <limits>

namespace ets1 {
namespace {
uint16_t u16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0] | (static_cast<uint16_t>(p[1]) << 8));
}
uint32_t u32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}
bool seekTo(FILE* f, uint32_t offset) {
    return std::fseek(f, static_cast<long>(offset), SEEK_SET) == 0;
}
void setError(std::string* error, const char* message) {
    if (error) *error = message;
}
}

ScsArchive::~ScsArchive() { close(); }

void ScsArchive::close() {
    if (file_) std::fclose(file_);
    file_ = nullptr;
    entries_.clear();
    lookup_.clear();
}

bool ScsArchive::open(const std::string& path, std::string* error) {
    close();
    FILE* candidate = std::fopen(path.c_str(), "rb");
    if (!candidate) { setError(error, "Unable to open archive"); return false; }

    if (std::fseek(candidate, 0, SEEK_END) != 0) {
        std::fclose(candidate); setError(error, "Unable to seek archive"); return false;
    }
    const long fileLength = std::ftell(candidate);
    if (fileLength < 22) {
        std::fclose(candidate); setError(error, "Archive is too small"); return false;
    }

    const size_t tailLength = static_cast<size_t>(std::min<long>(fileLength, 22 + 65535));
    std::vector<uint8_t> tail(tailLength);
    if (std::fseek(candidate, fileLength - static_cast<long>(tailLength), SEEK_SET) != 0 ||
        std::fread(tail.data(), 1, tail.size(), candidate) != tail.size()) {
        std::fclose(candidate); setError(error, "Unable to read ZIP directory footer"); return false;
    }

    size_t eocd = tail.size();
    for (size_t i = tail.size() - 22 + 1; i-- > 0;) {
        if (u32(&tail[i]) == 0x06054b50u) { eocd = i; break; }
    }
    if (eocd == tail.size()) {
        std::fclose(candidate); setError(error, "ZIP end-of-directory record not found"); return false;
    }

    const uint16_t disk = u16(&tail[eocd + 4]);
    const uint16_t directoryDisk = u16(&tail[eocd + 6]);
    const uint16_t entriesOnDisk = u16(&tail[eocd + 8]);
    const uint16_t entryCount = u16(&tail[eocd + 10]);
    const uint32_t directorySize = u32(&tail[eocd + 12]);
    const uint32_t directoryOffset = u32(&tail[eocd + 16]);
    if (disk != 0 || directoryDisk != 0 || entriesOnDisk != entryCount ||
        entryCount == 0xffff || directoryOffset == 0xffffffffu ||
        directorySize == 0xffffffffu ||
        static_cast<uint64_t>(directoryOffset) + directorySize > static_cast<uint64_t>(fileLength)) {
        std::fclose(candidate); setError(error, "Multi-disk or ZIP64 archive is not supported"); return false;
    }
    if (!seekTo(candidate, directoryOffset)) {
        std::fclose(candidate); setError(error, "Invalid central directory offset"); return false;
    }

    std::vector<Entry> parsed;
    parsed.reserve(entryCount);
    std::unordered_map<std::string, size_t> index;
    for (uint16_t i = 0; i < entryCount; ++i) {
        uint8_t header[46];
        if (std::fread(header, 1, sizeof(header), candidate) != sizeof(header) ||
            u32(header) != 0x02014b50u) {
            std::fclose(candidate); setError(error, "Invalid ZIP central directory entry"); return false;
        }
        const uint16_t method = u16(header + 10);
        const uint32_t compressed = u32(header + 20);
        const uint32_t uncompressed = u32(header + 24);
        const uint16_t nameLength = u16(header + 28);
        const uint16_t extraLength = u16(header + 30);
        const uint16_t commentLength = u16(header + 32);
        const uint32_t localOffset = u32(header + 42);
        if (nameLength == 0 || compressed == 0xffffffffu || uncompressed == 0xffffffffu ||
            localOffset == 0xffffffffu) {
            std::fclose(candidate); setError(error, "Unsupported ZIP64 or empty entry name"); return false;
        }
        std::string name(nameLength, '\0');
        if (std::fread(name.data(), 1, nameLength, candidate) != nameLength ||
            std::fseek(candidate, static_cast<long>(extraLength) + commentLength, SEEK_CUR) != 0) {
            std::fclose(candidate); setError(error, "Truncated ZIP directory entry"); return false;
        }
        Entry entry{name, uncompressed, compressed, localOffset, method};
        index[name] = parsed.size();
        parsed.push_back(std::move(entry));
    }

    file_ = candidate;
    entries_ = std::move(parsed);
    lookup_ = std::move(index);
    return true;
}

const ScsArchive::Entry* ScsArchive::find(const std::string& path) const {
    auto it = lookup_.find(path);
    return it == lookup_.end() ? nullptr : &entries_[it->second];
}

bool ScsArchive::readFile(const std::string& path, std::vector<uint8_t>& output,
                          std::string* error) const {
    output.clear();
    if (!file_) { setError(error, "Archive is not open"); return false; }
    const Entry* entry = find(path);
    if (!entry) { setError(error, "Entry not found"); return false; }
    if (entry->compression != 0 || entry->compressedSize != entry->size) {
        setError(error, "Entry uses compression; this reader currently supports stored entries only");
        return false;
    }

    uint8_t local[30];
    if (!seekTo(file_, entry->localHeaderOffset) ||
        std::fread(local, 1, sizeof(local), file_) != sizeof(local) ||
        u32(local) != 0x04034b50u) {
        setError(error, "Invalid local file header"); return false;
    }
    const uint16_t nameLength = u16(local + 26);
    const uint16_t extraLength = u16(local + 28);
    const uint64_t dataOffset = static_cast<uint64_t>(entry->localHeaderOffset) +
                                30u + nameLength + extraLength;
    if (dataOffset + entry->compressedSize > std::numeric_limits<uint32_t>::max() ||
        dataOffset + entry->compressedSize > static_cast<uint64_t>(std::numeric_limits<long>::max())) {
        setError(error, "Entry data offset is out of supported range"); return false;
    }
    if (std::fseek(file_, static_cast<long>(dataOffset), SEEK_SET) != 0) {
        setError(error, "Unable to seek to entry data"); return false;
    }
    output.resize(entry->size);
    if (entry->size && std::fread(output.data(), 1, entry->size, file_) != entry->size) {
        output.clear(); setError(error, "Truncated entry data"); return false;
    }
    return true;
}


bool ScsArchive::readPrefix(const std::string& path, size_t maxBytes,
                            std::vector<uint8_t>& output, std::string* error) const {
    output.clear();
    if (!file_) { setError(error, "Archive is not open"); return false; }
    const Entry* entry = find(path);
    if (!entry) { setError(error, "Entry not found"); return false; }
    if (entry->compression != 0 || entry->compressedSize != entry->size) {
        setError(error, "Entry uses compression; prefix reader supports stored entries only");
        return false;
    }
    uint8_t local[30];
    if (!seekTo(file_, entry->localHeaderOffset) ||
        std::fread(local, 1, sizeof(local), file_) != sizeof(local) ||
        u32(local) != 0x04034b50u) {
        setError(error, "Invalid local file header"); return false;
    }
    const uint16_t nameLength = u16(local + 26);
    const uint16_t extraLength = u16(local + 28);
    const uint64_t dataOffset = static_cast<uint64_t>(entry->localHeaderOffset) +
                                30u + nameLength + extraLength;
    const size_t amount = std::min<size_t>(entry->size, maxBytes);
    if (dataOffset + amount > static_cast<uint64_t>(std::numeric_limits<long>::max())) {
        setError(error, "Entry prefix offset is out of supported range"); return false;
    }
    if (std::fseek(file_, static_cast<long>(dataOffset), SEEK_SET) != 0) {
        setError(error, "Unable to seek to entry prefix"); return false;
    }
    output.resize(amount);
    if (amount && std::fread(output.data(), 1, amount, file_) != amount) {
        output.clear(); setError(error, "Truncated entry prefix"); return false;
    }
    return true;
}

} // namespace ets1
