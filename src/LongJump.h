#pragma once

#include "SuperSprint.h"

#include <cmath>
#include <numbers>

namespace parcool {

// ParCool 4.0.2.0 action 10, evaluated immediately after the sprint actions.
// This is a one-shot Action. It has no ContinuableAction restart delay.
class LongJump {
public:
    static constexpr int startCost = costs::long_jump.start;

    bool   started      = false;
    int    cooldownTick = 0;
    float  yawDegrees   = 0;
    double x            = 0;
    double z            = 0;

    constexpr void reset() noexcept { *this = LongJump{}; }

    // On a true return, perform one vanilla jump from the ground, clear
    // grounded state and REPLACE velocity with {x, jumpY(postJumpY), z}.
    // The incoming velocity is used only to choose direction and eligibility.
    bool step(
        Input const&       input,
        Motion&            motion,
        SuperSprint const& sprint,
        bool               shiftDown,
        double             vx,
        double             vy,
        double             vz,
        float              viewYawDegrees,
        bool               allowLongJump = true,
        bool               hideInBlock   = false
    ) noexcept {
        started = false;
        if (cooldownTick > 0) --cooldownTick;

        // InputState counts a press edge as tick zero after at least one
        // key-up sample. The previous duration is latched on release.
        int const  duration = pressedTicks;
        bool const released = wasDown && !shiftDown;
        wasDown             = shiftDown;
        if (!shiftDown) pressedTicks = -1;
        else if (pressedTicks < 11) ++pressedTicks;

        if (!released || duration >= 11 || cooldownTick > 0 || !sprint.longJumpWindow()) return false;
        if (!input.enabled || !allowLongJump || hideInBlock || !input.onGround || input.inFluid || input.spectator
            || input.flying || input.fallFlying || motion.exhausted)
            return false;
        double const lengthSquared = vx * vx + vy * vy + vz * vz;
        if (lengthSquared < 1.0e-5 || !std::isfinite(lengthSquared) || !std::isfinite(viewYawDegrees)) return false;

        constexpr double pi          = std::numbers::pi;
        float const      movementYaw = static_cast<float>(std::atan2(-vx, vz) * (180.0 / pi));
        // The JAR passes degree values to MathUtil.rotLerp, which calls
        // warpRadian on their difference. Preserve that exact 2*pi period.
        double const delta   = viewYawDegrees - movementYaw;
        float const  wrapped = static_cast<float>(delta - 2 * pi * std::floor((delta + pi) / (2 * pi)));
        yawDegrees           = movementYaw + (static_cast<float>(duration) / 11.0f) * wrapped;
        double const radians = yawDegrees * (pi / 180.0);
        x                    = -std::sin(radians) * 0.7;
        z                    = std::cos(radians) * 0.7;
        cooldownTick         = 30;
        motion.consume(input, startCost);
        started = true;
        return true;
    }

    [[nodiscard]] static constexpr double jumpY(double postJumpY) noexcept { return postJumpY * 1.16667; }

    [[nodiscard]] constexpr bool showStatus(SuperSprint const& sprint, Motion const& motion) const noexcept {
        return cooldownTick > 20 || (sprint.notDoingTick < 11 && cooldownTick == 0 && !motion.exhausted);
    }

    [[nodiscard]] constexpr float progress(SuperSprint const& sprint) const noexcept {
        if (cooldownTick > 20) return static_cast<float>(cooldownTick - 20) / 10.f;
        float const elapsed = static_cast<float>(sprint.tickSinceStarted) - static_cast<float>(sprint.notDoingTick);
        return elapsed <= 0 ? 0.f : elapsed >= 14 ? 1.f : elapsed / 14.f;
    }

private:
    int  pressedTicks = 0;
    bool wasDown      = false;
};

} // namespace parcool
