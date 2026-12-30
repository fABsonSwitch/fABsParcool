#pragma once

#include "Motion.h"

namespace parcool {

// Action 6 in ParCool 4.0.2.0. Super Sprint supplies state to other actions.
// Fast Run owns the speed modifier, sprint mark and animation.
struct SuperSprint {
    bool doing            = false;
    int  doingTick        = 0;
    int  notDoingTick     = 0;
    int  tickSinceStarted = 100; // Action constructor default

    constexpr void reset() noexcept { *this = SuperSprint{}; }

    // Step after Motion so Fast Run's working cost can cause exhaustion
    // before Super Sprint checks eligibility on the same tick.
    constexpr void step(
        Input const&  input,
        Motion const& motion,
        bool          enableActionsWithSprint = false,
        bool          allowSuperSprint        = true
    ) noexcept {
        // ContinuableAction.tick counts the old state before start/finish.
        doingTick    = doing ? increment(doingTick) : 0;
        notDoingTick = doing ? 0 : increment(notDoingTick);
        if (tickSinceStarted >= 0) tickSinceStarted = increment(tickSinceStarted);

        bool const permitted = input.enabled && allowSuperSprint && !input.spectator && !input.flying
                            && !input.fallFlying && !input.inFluid && !motion.exhausted;
        bool const active =
            permitted && (doing || notDoingTick >= 3) && (enableActionsWithSprint ? input.sprinting : motion.running);
        if (!doing && active) tickSinceStarted = 0;
        doing = active;
    }

    // Only the sprint timing part of LongJump.canStart. The caller must
    // still check the shift release, cooldown, velocity and shared gates.
    [[nodiscard]] constexpr bool longJumpWindow() const noexcept {
        auto const elapsed = static_cast<unsigned>(tickSinceStarted) - static_cast<unsigned>(notDoingTick);
        return notDoingTick < 11 && static_cast<int>(elapsed) >= 14;
    }

private:
    static constexpr int increment(int n) noexcept {
        // Java int arithmetic wraps. Avoid signed overflow in C++.
        return static_cast<int>(static_cast<unsigned>(n) + 1u);
    }
};

} // namespace parcool
