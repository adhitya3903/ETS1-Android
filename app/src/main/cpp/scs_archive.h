#pragma once
#include <cstdint>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <vector>

namespace ets1 {

// Reader for the ZIP-compatible, uncompressed entries used by the supplied ETS1 base.scs.
// It indexes central-directory metadata and reads individual files on demand.
class ScsArchive {
public:
    struct Entry {
        std::string name;
        uint32_t size = 0;
        uint32_t compressedSize = 0;
        uint32_t localHeaderOffset = 0;
        uint16_t compression = 0;
    };

    ScsArchive() = default;
    ~ScsArchive();
    ScsArchive(const ScsArchive&) = delete;
    ScsArchive& operator=(const ScsArchive&) = delete;

    bool open(const std::string& path, std::string* error = nullptr);
    void close();
    bool isOpen() const { return file_ != nullptr; }
    size_t entryCount() const { return entries_.size(); }
    const std::vector<Entry>& entries() const { return entries_; }
    const Entry* find(const std::string& path) const;
    bool readFile(const std::string& path, std::vector<uint8_t>& output,
                  std::string* error = nullptr) const;
    // Reads only the first maxBytes of an uncompressed archive entry.
    bool readPrefix(const std::string& path, size_t maxBytes, std::vector<uint8_t>& output,
                    std::string* error = nullptr) const;

private:
    FILE* file_ = nullptr;
    std::vector<Entry> entries_;
    std::unordered_map<std::string, size_t> lookup_;
    std::unordered_map<std::string, size_t> normalizedLookup_;
};

} // namespace ets1
