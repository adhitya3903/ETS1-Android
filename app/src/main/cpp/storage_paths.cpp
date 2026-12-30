#include "storage_paths.h"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <sys/stat.h>
#include <sys/types.h>

namespace ets1 {
namespace {

bool makeDirectory(const std::string& path, std::string* error) {
    if (mkdir(path.c_str(), 0770) == 0 || errno == EEXIST) {
        struct stat info {};
        if (stat(path.c_str(), &info) == 0 && S_ISDIR(info.st_mode)) return true;
    }
    if (error) *error = "Cannot create directory " + path + ": " + std::strerror(errno);
    return false;
}

} // namespace

bool initializeStorage(const std::string& appFilesDirectory,
                       StoragePaths& paths,
                       std::string* error) {
    paths.root = appFilesDirectory;
    paths.documents = paths.root + "/Documents";
    paths.metadata = paths.root + "/Metadata";
    paths.others = paths.root + "/Others";
    paths.save = paths.documents + "/save";
    paths.mods = paths.documents + "/mod";
    paths.music = paths.documents + "/music";
    paths.screenshots = paths.documents + "/screenshot";
    paths.config = paths.documents + "/config.cfg";
    paths.log = paths.others + "/eurotrucks.log";
    paths.baseArchive = paths.metadata + "/base.scs";

    const std::string directories[] = {
        paths.documents, paths.metadata, paths.others,
        paths.save, paths.mods, paths.music, paths.screenshots
    };
    for (const std::string& directory : directories) {
        if (!makeDirectory(directory, error)) return false;
    }
    return true;
}

bool appendGameLog(const StoragePaths& paths, const std::string& message) {
    FILE* file = std::fopen(paths.log.c_str(), "ab");
    if (!file) return false;
    const bool ok = std::fwrite(message.data(), 1, message.size(), file) == message.size()
                 && std::fwrite("\n", 1, 1, file) == 1;
    std::fclose(file);
    return ok;
}

} // namespace ets1
