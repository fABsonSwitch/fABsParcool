#pragma once

#include "SuperSprint.h"

namespace parcool {

// Action 13 selects a client animation after a real jump. It never adds
// velocity or spends stamina. Process it after Dive and before Crawl.
class TrickJump {
public:
    enum class Type { None, Back, Forward, Stride };

    static constexpr double sweepLength = 3.5;
    static constexpr double inset       = 0.1;

    bool jumped       = false;
    bool strideMirror = false;
    Type choice       = Type::None;

    constexpr void reset() noexcept { *this = TrickJump{}; }
    constexpr void onJump() noexcept { jumped = true; }

    // Compare horizontal look * 3.5 to the displacement after sweeping
    // the player's bounding box deflated by 0.1 on every side.
    [[nodiscard]] static constexpr bool isPathClear(double x, double z, double clippedX, double clippedZ) noexcept {
        double const dx = x - clippedX;
        double const dz = z - clippedZ;
        return dx >= -1.0e-4 && dx <= 1.0e-4 && dz >= -1.0e-4 && dz <= 1.0e-4;
    }

    // Supply a uniform draw from [0,7]. Only a clear sprint jump after a
    // longer ground contact uses the draw. Direction counters tick even
    // when no jump event has arrived.
    constexpr Type step(
        Input const&       input,
        Motion const&      motion,
        SuperSprint const& sprint,
        bool               forwardDown,
        bool               backwardDown,
        bool               clearAhead,
        int                random8,
        bool               allowTrick = true,
        bool               diving     = false,
        bool               movementLocked = false
    ) noexcept {
        choice = Type::None;
        countPress(forwardTicks, forwardDown);
        countPress(backwardTicks, backwardDown);
        // AdditionalProperties.StatusTick starts each new state at zero.
        if (input.onGround != grounded) {
            lastGroundDuration = groundDuration;
            groundDuration     = 0;
            grounded           = input.onGround;
        } else if (grounded && groundDuration < 3) {
            ++groundDuration;
        }
        if (!jumped || !allowTrick || !input.enabled || motion.exhausted || input.spectator || input.inFluid
            || input.flying || input.fallFlying || !input.standing || diving)
            return choice;

        // The JAR consumes the event on entry to canStart, before any
        // directional test. A blocked sprint cannot use the forward fallback.
        jumped = false;
        // Epic ParCool cancels TryToStart after canStart has consumed the
        // jump. Never replay it or flip the stride side on recovery.
        if (movementLocked) return choice;
        if (recent(backwardTicks)) {
            choice = Type::Back;
        } else if (sprint.doing) {
            if (!clearAhead) return choice;
            if (grounded || lastGroundDuration < 3) {
                strideMirror = !strideMirror;
                choice       = Type::Stride;
            } else if (random8 != 0 || recent(forwardTicks)) {
                choice = Type::Forward;
            }
        } else if (recent(forwardTicks)) {
            choice = Type::Forward;
        }
        return choice;
    }

private:
    int  forwardTicks       = 0;
    int  backwardTicks      = 0;
    bool grounded           = false;
    int  groundDuration     = 0;
    int  lastGroundDuration = 0;

    static constexpr void countPress(int& count, bool down) noexcept {
        if (!down) count = -1;
        else if (count < 5) ++count;
    }

    static constexpr bool recent(int count) noexcept { return count >= 0 && count < 5; }
};

} // namespace parcool
