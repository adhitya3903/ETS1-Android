#include "frame_stats.h"

#include <cassert>
#include <cmath>

int main() {
    ets1::FrameStats stats;
    assert(!stats.ready());
    stats.frame(1000);
    for (std::uint64_t t = 1016; t <= 2000; t += 16) stats.frame(t);
    assert(stats.ready());
    assert(stats.fps() >= 60 && stats.fps() <= 64);
    assert(std::fabs(stats.averageFrameMs() - (1000.0f / stats.fps())) < 0.01f);

    // Counter remains stable if the clock repeats or moves backwards.
    const int previous = stats.fps();
    stats.frame(1990);
    assert(stats.fps() == previous);
    return 0;
}
