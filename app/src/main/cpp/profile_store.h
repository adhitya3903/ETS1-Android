#pragma once

#include <string>
#include <vector>

namespace ets1 {

struct DriverProfile {
    std::string id;
    std::string displayName;
};

struct CareerState {
    int money = 0;
    int experience = 0;
    int truckId = 0;
    std::string currentCity;
};

// Small, versioned profile storage. It deliberately stores only port-owned
// career state; it does not pretend to decode proprietary ETS1 .sii saves.
class ProfileStore {
public:
    explicit ProfileStore(std::string root);
    bool create(const std::string& displayName, DriverProfile& profile,
                std::string* error = nullptr) const;
    std::vector<DriverProfile> list(std::string* error = nullptr) const;
    bool select(const std::string& id, std::string* error = nullptr) const;
    bool active(DriverProfile& profile, std::string* error = nullptr) const;
    bool saveCareer(const std::string& id, const CareerState& state,
                    std::string* error = nullptr) const;
    bool loadCareer(const std::string& id, CareerState& state,
                    std::string* error = nullptr) const;
private:
    std::string root_;
};

} // namespace ets1
