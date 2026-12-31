#include "session_controller.h"
#include <cassert>

int main() {
    ets1::SessionController session;
    assert(session.mode() == ets1::SessionMode::Offline);
    assert(session.state() == ets1::SessionState::OfflineReady);
    assert(session.offlineAvailable());

    assert(!session.beginPrivateSession(""));
    assert(session.beginPrivateSession("127.0.0.1:27015"));
    assert(session.state() == ets1::SessionState::Connecting);
    assert(!session.beginPrivateSession("another-host"));
    assert(session.finishConnect(true));
    assert(session.mode() == ets1::SessionMode::OnlinePrivate);
    assert(session.state() == ets1::SessionState::Online);

    session.disconnect();
    assert(session.mode() == ets1::SessionMode::Offline);
    assert(session.state() == ets1::SessionState::OfflineReady);
    assert(session.endpoint().empty());

    assert(session.beginPrivateSession("127.0.0.1:27015"));
    assert(!session.finishConnect(false));
    assert(session.offlineAvailable());
    assert(session.mode() == ets1::SessionMode::Offline);
    assert(session.state() == ets1::SessionState::OfflineReady);
    return 0;
}
