#pragma once

#include <string>

namespace ets1 {

enum class SessionMode { Offline, OnlinePrivate };
enum class SessionState { OfflineReady, Connecting, Online, ConnectionLost };

// Offline is the default and never depends on network availability.
// Online sessions are opt-in and may fail without disabling offline play.
class SessionController {
public:
    SessionController();

    bool beginPrivateSession(const std::string& endpoint);
    bool finishConnect(bool success);
    void disconnect();

    SessionMode mode() const { return mode_; }
    SessionState state() const { return state_; }
    bool offlineAvailable() const { return true; }
    const std::string& endpoint() const { return endpoint_; }

private:
    SessionMode mode_;
    SessionState state_;
    std::string endpoint_;
};

} // namespace ets1
