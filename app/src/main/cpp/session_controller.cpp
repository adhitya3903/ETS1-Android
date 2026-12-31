#include "session_controller.h"

namespace ets1 {

SessionController::SessionController()
    : mode_(SessionMode::Offline), state_(SessionState::OfflineReady) {}

bool SessionController::beginPrivateSession(const std::string& endpoint) {
    if (endpoint.empty() || state_ == SessionState::Connecting) return false;
    endpoint_ = endpoint;
    mode_ = SessionMode::OnlinePrivate;
    state_ = SessionState::Connecting;
    return true;
}

bool SessionController::finishConnect(bool success) {
    if (state_ != SessionState::Connecting) return false;
    if (success) {
        state_ = SessionState::Online;
        return true;
    }
    // A failed online attempt returns cleanly to offline play.
    disconnect();
    return false;
}

void SessionController::disconnect() {
    mode_ = SessionMode::Offline;
    state_ = SessionState::OfflineReady;
    endpoint_.clear();
}

} // namespace ets1
