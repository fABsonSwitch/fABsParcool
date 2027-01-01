#pragma once

#include "Slide.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace parcool {

// Action 24 is started by a server fall event, never by a client key press.
class Breakfall {
public:
    enum class Mode { None, Roll, Tap };
    struct Landing {
        Mode  mode       = Mode::None;
        bool  perfect    = false;
        bool  cancelled  = false;
        float multiplier = 1;
        float distance   = 0;
    };
    struct Effect {
        bool  active   = false;
        bool  started  = false;
        bool  perfect  = false;
        bool  roll     = false;
        float x        = 0;
        float z        = 0;
        float distance = 0;
    };

    static constexpr int startCost = costs::breakfall.start;
    static constexpr int duration  = 10;

    constexpr void reset() noexcept { *this = Breakfall{}; }

    [[nodiscard]] static constexpr bool eligible(Input const& input, Motion const& motion, bool permitted) noexcept {
        return permitted && input.enabled && !input.spectator && !input.inFluid && !input.flying && !input.fallFlying
            && !input.swimPose && (input.standing || input.slowed) && !motion.exhausted;
    }

    constexpr void sample(bool held, bool forward) noexcept {
        mode = held ? (forward ? Mode::Roll : Mode::Tap) : Mode::None;
    }

    constexpr void serverTick() noexcept {
        // Switching between Roll and Tap does not reset the timing window.
        if (mode == Mode::None) inputTick = 0;
        else if (inputTick < 0x7fffffff) ++inputTick;
    }

    static constexpr double reductionFor(bool boots) noexcept {return boots ? .4+.15 : .4;}

    [[nodiscard]] Landing
    land(bool permitted, float distance, float multiplier, int timingTicks = 0, double reduction = 0.4) const noexcept {
        Landing result{.multiplier = multiplier, .distance = distance};
        if (!permitted || mode == Mode::None || !(distance > 0) || !(multiplier > 0) || !std::isfinite(distance)
            || !std::isfinite(multiplier) || !std::isfinite(reduction))
            return result;
        result.mode = mode;
        if (timingTicks > 0) {
            result.perfect  = inputTick <= timingTicks;
            reduction      *= result.perfect ? 1.2 : 0.8;
        }
        reduction          = std::clamp(reduction, 0.0, 1.0);
        result.multiplier *= static_cast<float>(1.0 - reduction);
        result.cancelled   = distance < 15.0 * reduction;
        return result;
    }

    // Consume the confirmed event once. Ten local self-movement samples
    // use the captured roll direction or zero XZ for Tap. Preserve Y.
    [[nodiscard]] Effect localTick(
        Landing const& landing,
        Input const&   input,
        Motion&        motion,
        float          yawDegrees,
        float          playerSpeed
    ) noexcept {
        effect.started = false;
        if (landing.mode != Mode::None) {
            motion.consume(input, startCost);
            effect = {true, true, landing.perfect, landing.mode == Mode::Roll, 0, 0, landing.distance};
            if (effect.roll) {
                double const speed   = Slide::startSpeed(playerSpeed);
                double const radians = yawDegrees * (std::numbers::pi / 180.0);
                effect.x             = static_cast<float>(-std::sin(radians) * speed);
                effect.z             = static_cast<float>(std::cos(radians) * speed);
            }
            remaining = duration;
        }
        if (!input.enabled || remaining == 0 || !std::isfinite(effect.x) || !std::isfinite(effect.z)) {
            effect    = {};
            remaining = 0;
        } else {
            --remaining;
        }
        return effect;
    }

private:
    Mode   mode      = Mode::None;
    int    inputTick = 0;
    int    remaining = 0;
    Effect effect;
};

} // namespace parcool
