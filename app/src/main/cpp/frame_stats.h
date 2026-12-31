#pragma once

#include <cstdint>

namespace ets1 {

// Lightweight CPU-side frame-rate telemetry. The caller supplies monotonic
// milliseconds so this module remains deterministic and easy to test.
class FrameStats {
public:
    void frame(std::uint64_t nowMs);
    int fps() const { return fps_; }
    float averageFrameMs() const { return averageFrameMs_; }
    bool ready() const { return ready_; }

private:
    std::uint64_t windowStartMs_ = 0;
    std::uint32_t framesInWindow_ = 0;
    int fps_ = 0;
    float averageFrameMs_ = 0.0f;
    bool initialized_ = false;
    bool ready_ = false;
};

} // namespace ets1
