#include "profile_store.h"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>

namespace ets1 {
namespace {
void fail(std::string* out, const std::string& value) { if (out) *out = value; }
bool safeId(const std::string& id) {
    return !id.empty() && id.size() <= 48 &&
        std::all_of(id.begin(), id.end(), [](unsigned char c) {
            return std::isalnum(c) || c == '-' || c == '_';
        });
}
bool ensureDir(const std::string& path) {
    if (mkdir(path.c_str(), 0700) == 0 || errno == EEXIST) {
        struct stat st{}; return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
    }
    return false;
}
bool writeAtomic(const std::string& path, const std::string& data) {
    const std::string temp = path + ".tmp";
    const int fd = open(temp.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) return false;
    size_t done = 0;
    while (done < data.size()) {
        const ssize_t n = write(fd, data.data() + done, data.size() - done);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) {
            close(fd);
            unlink(temp.c_str());
            return false;
        }
        done += static_cast<size_t>(n);
    }

    // Always close the descriptor, even when fsync fails. Keep the previous
    // save intact unless the complete temporary file is durable and renamed.
    const bool synced = fsync(fd) == 0;
    const bool closed = close(fd) == 0;
    const bool renamed = synced && closed && rename(temp.c_str(), path.c_str()) == 0;
    if (!renamed) unlink(temp.c_str());
    return renamed;
}
std::string cleanName(const std::string& name) {
    std::string out;
    for (unsigned char c : name) if (c >= 32 && c != 127) out.push_back(static_cast<char>(c));
    while (!out.empty() && std::isspace(static_cast<unsigned char>(out.front()))) out.erase(out.begin());
    while (!out.empty() && std::isspace(static_cast<unsigned char>(out.back()))) out.pop_back();
    if (out.size() > 48) out.resize(48);
    return out;
}
}
ProfileStore::ProfileStore(std::string root) : root_(std::move(root)) {}

bool ProfileStore::create(const std::string& displayName, DriverProfile& profile,
                          std::string* error) const {
    const std::string name = cleanName(displayName);
    if (name.empty()) { fail(error, "Profile name is empty"); return false; }
    if (!ensureDir(root_)) { fail(error, "Cannot create profile directory"); return false; }
    std::string id;
    for (unsigned char c : name) {
        if (std::isalnum(c)) id.push_back(static_cast<char>(std::tolower(c)));
        else if ((c == ' ' || c == '-' || c == '_') && !id.empty() && id.back() != '-') id.push_back('-');
    }
    while (!id.empty() && id.back() == '-') id.pop_back();
    if (id.empty()) id = "driver";
    const std::string base = id;
    for (unsigned int suffix = 2; access((root_ + "/" + id).c_str(), F_OK) == 0; ++suffix)
        id = base + "-" + std::to_string(suffix);
    if (!safeId(id) || !ensureDir(root_ + "/" + id)) {
        fail(error, "Cannot create profile slot"); return false;
    }
    std::ostringstream meta; meta << "ETS1_ANDROID_PROFILE 1\nname=" << name << "\n";
    if (!writeAtomic(root_ + "/" + id + "/profile.cfg", meta.str())) {
        fail(error, "Cannot write profile metadata"); return false;
    }
    profile = {id, name};
    return true;
}

std::vector<DriverProfile> ProfileStore::list(std::string* error) const {
    std::vector<DriverProfile> out;
    DIR* dir = opendir(root_.c_str());
    if (!dir) { if (errno != ENOENT) fail(error, "Cannot read profile directory"); return out; }
    while (dirent* e = readdir(dir)) {
        const std::string id = e->d_name;
        if (!safeId(id)) continue;
        std::ifstream in(root_ + "/" + id + "/profile.cfg");
        std::string header, line, name;
        if (!std::getline(in, header) || header != "ETS1_ANDROID_PROFILE 1") continue;
        while (std::getline(in, line)) if (line.rfind("name=", 0) == 0) name = line.substr(5);
        if (!name.empty()) out.push_back({id, name});
    }
    closedir(dir);
    std::sort(out.begin(), out.end(), [](const DriverProfile& a, const DriverProfile& b) {
        return a.displayName < b.displayName;
    });
    return out;
}
bool ProfileStore::select(const std::string& id, std::string* error) const {
    if (!safeId(id)) { fail(error, "Invalid profile id"); return false; }
    DriverProfile p; bool found = false;
    for (const auto& item : list(error)) if (item.id == id) { p = item; found = true; break; }
    if (!found) { fail(error, "Profile does not exist"); return false; }
    if (!ensureDir(root_)) { fail(error, "Cannot access profile directory"); return false; }
    if (!writeAtomic(root_ + "/active.cfg", id + "\n")) { fail(error, "Cannot select profile"); return false; }
    return true;
}
bool ProfileStore::active(DriverProfile& profile, std::string* error) const {
    std::ifstream in(root_ + "/active.cfg"); std::string id;
    if (!(in >> id) || !safeId(id)) { fail(error, "No active profile"); return false; }
    for (const auto& item : list(error)) if (item.id == id) { profile = item; return true; }
    fail(error, "Active profile is missing"); return false;
}
bool ProfileStore::saveCareer(const std::string& id, const CareerState& s,
                              std::string* error) const {
    if (!safeId(id) || s.money < 0 || s.experience < 0 || s.truckId < 0) {
        fail(error, "Invalid career state"); return false;
    }
    bool exists = false; for (const auto& p : list(error)) if (p.id == id) exists = true;
    if (!exists) { fail(error, "Profile does not exist"); return false; }
    std::ostringstream out;
    out << "ETS1_ANDROID_CAREER 1\nmoney=" << s.money << "\nexperience=" << s.experience
        << "\ntruck_id=" << s.truckId << "\ncity=";
    for (char c : s.currentCity) if (c != '\n' && c != '\r') out << c;
    out << "\n";
    if (!writeAtomic(root_ + "/" + id + "/career.cfg", out.str())) {
        fail(error, "Cannot write career save"); return false;
    }
    return true;
}
bool ProfileStore::loadCareer(const std::string& id, CareerState& state,
                              std::string* error) const {
    if (!safeId(id)) { fail(error, "Invalid profile id"); return false; }
    std::ifstream in(root_ + "/" + id + "/career.cfg");
    std::string line; if (!std::getline(in, line) || line != "ETS1_ANDROID_CAREER 1") {
        fail(error, "Career save is missing or has an unsupported version"); return false;
    }
    CareerState next; bool money=false, xp=false, truck=false, city=false;
    while (std::getline(in, line)) {
        const size_t eq = line.find('='); if (eq == std::string::npos) continue;
        const std::string key=line.substr(0,eq), value=line.substr(eq+1);
        char* end=nullptr; errno=0;
        if (key=="money" || key=="experience" || key=="truck_id") {
            const long v=std::strtol(value.c_str(), &end, 10);
            if (errno || end==value.c_str() || *end || v<0 || v>2147483647L) {
                fail(error, "Invalid numeric career field"); return false;
            }
            if(key=="money"){next.money=static_cast<int>(v);money=true;}
            if(key=="experience"){next.experience=static_cast<int>(v);xp=true;}
            if(key=="truck_id"){next.truckId=static_cast<int>(v);truck=true;}
        } else if(key=="city"){next.currentCity=value;city=true;}
    }
    if(!money||!xp||!truck||!city){fail(error,"Career save is incomplete");return false;}
    state=next; return true;
}
} // namespace ets1
