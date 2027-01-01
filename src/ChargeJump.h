#pragma once

#include "Motion.h"

namespace parcool {

// Action 25. The jump event precedes the local player's post-tick actions.
class ChargeJump {
public:
    static constexpr int duration   = 10;
    static constexpr int finishCost = costs::charge_jump.finish;

    bool doing           = false;
    bool started         = false;
    bool finished        = false;
    bool jumpTriggered   = false;
    int  chargingTick    = 0;
    int  oldChargingTick = 0;

    constexpr void                reset() noexcept { *this = ChargeJump{}; }
    [[nodiscard]] constexpr bool  isCharging() const noexcept { return chargingTick > 0 || oldChargingTick > 0; }
    [[nodiscard]] constexpr float progress(float partialTick = 1.0f) const noexcept {
        return (static_cast<float>(oldChargingTick) + partialTick * static_cast<float>(chargingTick - oldChargingTick))
             / static_cast<float>(duration);
    }

    // Add the returned delta only to Y of the existing vanilla jump velocity.
    // Keep the trigger until finish so a cancelled charge has no stamina cost.
    [[nodiscard]] constexpr double onJump(double powerScale = 1.0) noexcept {
        if (!doing || jumpTriggered) return 0.0;
        jumpTriggered = true;
        return powerScale * 0.16 * chargingTick / duration;
    }

    constexpr void step(
        Input const& input,
        Motion&      motion,
        bool         shiftDown,
        float        forwardImpulse,
        float        leftImpulse,
        bool         allowChargeJump = true
    ) noexcept {
        started = finished = false;
        if (!doing) jumpTriggered = false;

        // ParCoolKeyBinds.InputState starts at zero, records the release
        // edge as tick zero and latches the previous duration on press.
        if (shiftDown) {
            if (releasedTicks >= 0) previousReleaseLongEnough = releasedTicks > 5;
            releasedTicks = -1;
        } else if (releasedTicks < 6) {
            ++releasedTicks;
        }

        bool const still = stationary(forwardImpulse) && stationary(leftImpulse);
        oldChargingTick  = chargingTick;
        if (!input.onGround) {
            chargingTick = 0;
        } else if (shiftDown && previousReleaseLongEnough && still) {
            if (chargingTick < duration) ++chargingTick;
        } else if (chargingTick > 0) {
            --chargingTick;
        }

        // The Java action ticks its charge before checking start or continue.
        bool const permitted = input.enabled && allowChargeJump && !input.spectator && !input.flying
                            && !input.fallFlying && !input.inFluid && !motion.exhausted;
        bool const ready     = delay.tick(doing);
        bool const active    = permitted && isCharging() && (doing ? !jumpTriggered && still : ready);
        started              = !doing && active;
        finished             = doing && !active;
        doing                = active;
        if (finished) {
            if (jumpTriggered) motion.consume(input, finishCost);
            oldChargingTick = chargingTick = 0;
        }
    }

private:
    StartDelay delay;
    int        releasedTicks             = 0;
    bool       previousReleaseLongEnough = false;

    static constexpr bool stationary(float impulse) noexcept {
        // Java widens the float to double before the strict comparison.
        return impulse > -1.0e-4 && impulse < 1.0e-4;
    }
};

} // namespace parcool
