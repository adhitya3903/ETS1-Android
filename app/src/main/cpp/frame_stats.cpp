#include "frame_stats.h"

namespace ets1 {

void FrameStats::frame(std::uint64_t nowMs) {
    if (!initialized_) {
        initialized_ = true;
        windowStartMs_ = nowMs;
        framesInWindow_ = 1;
        return;
    }

    ++framesInWindow_;
    const std::uint64_t elapsed = nowMs >= windowStartMs_ ? nowMs - windowStartMs_ : 0;
    if (elapsed < 1000) return;

    fps_ = elapsed == 0 ? 0 : static_cast<int>(
        (static_cast<std::uint64_t>(framesInWindow_) * 1000ULL + elapsed / 2ULL) / elapsed);
    averageFrameMs_ = fps_ > 0 ? 1000.0f / static_cast<float>(fps_) : 0.0f;
    ready_ = true;
    windowStartMs_ = nowMs;
    framesInWindow_ = 0;
}

} // namespace ets1
