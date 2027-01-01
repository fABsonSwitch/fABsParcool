#pragma once

#include "Obstacle.h"

namespace parcool {

// Movement over the last local tick, as Java reads from position - xo. Bedrock
// has already copied the current position to mPosPrev when normalTick returns,
// so keep the previous feet position here.
struct StepSample {
    static constexpr double limit = 8.; // longer is a teleport, not a step

    bool             valid{};
    unsigned         tick{};
    obstacle::Vector feet{}, delta{};

    obstacle::Vector const& update(unsigned now, obstacle::Vector const& at) noexcept {
        bool finite = true;
        for (double v : at) finite = finite && std::isfinite(v);
        bool step = finite && valid && now - tick == 1u;
        for (int i = 0; i < 3; ++i) {
            delta[i] = step ? at[i] - feet[i] : 0.;
            if (std::abs(delta[i]) > limit) step = false;
        }
        if (!step) delta = {};
        valid = finite;
        tick  = now;
        feet  = at;
        return delta;
    }
};

} // namespace parcool
