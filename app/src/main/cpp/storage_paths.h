#pragma once

#include <string>

namespace ets1 {

struct StoragePaths {
    std::string root;
    std::string documents;
    std::string metadata;
    std::string others;
    std::string save;
    std::string mods;
    std::string music;
    std::string screenshots;
    std::string config;
    std::string log;
    std::string baseArchive;
};

// Creates the user-visible ETS1 directory layout below Android's app files directory.
bool initializeStorage(const std::string& appFilesDirectory,
                       StoragePaths& paths,
                       std::string* error = nullptr);

// Appends one timestamp-free line to Documents/../Others/eurotrucks.log.
bool appendGameLog(const StoragePaths& paths, const std::string& message);

} // namespace ets1
