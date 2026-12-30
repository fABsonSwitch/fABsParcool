#pragma once

#include "Wall.h"

#include <cmath>

namespace parcool {

// ParCool 4.0.2.0 actions 18 and 19. The caller owns eligibility, request
// timing, stamina and collision queries. Positions refer to the player's feet.
struct LedgeExit {
    using Vector = obstacle::Vector;
    using Box    = obstacle::Box;
    enum class Type { None, Jump, Swooce, Climb, Castaway };

    Type            type = Type::None;
    Vector          start{}, destination{};
    Wall::Direction direction{};
    int             duration = 0;

    constexpr void reset() noexcept { *this = {}; }

    // HangOn supplies a fresh jump press, zero cooldown and a current hang.
    // The look vector is the player's horizontal unit vector, ignoring pitch.
    static constexpr bool wantsCastaway(Wall::Direction wall, Vector look, bool backward) noexcept {
        auto const normal = wall.asVec();
        return backward && normal[0] * look[0] + normal[2] * look[2] > .98;
    }

    // clear(box) is true when the whole world-space box is unobstructed.
    // Pass the original HangState hand box, without a second collision offset.
    template<class Clear>
    bool select(bool castaway, Wall::Direction wall, Box hand, Box body, Vector feet,
                bool allowCrawl, Clear&& clear) {
        reset();
        if (!wall || !body.valid() || wall.x < -1 || wall.x > 1 || wall.z < -1 || wall.z > 1) return false;
        for (double value : feet)
            if (!std::isfinite(value)) return false;
        if (castaway) {
            auto const core = body.inset(.1);
            if (!core.valid() || !clear(core.sweptBounds({0., -2., 0.}))) return false;
            type = Type::Castaway;
            duration = 14;
        } else {
            if (!hand.valid()) return false;
            Vector const target{(hand.min[0] + hand.max[0]) * .5, hand.min[1], (hand.min[2] + hand.max[2]) * .5};
            double const x = (body.max[0] - body.min[0]) * .6;
            double const z = (body.max[2] - body.min[2]) * .6;
            double const height = body.max[1] - body.min[1];
            Box room{{target[0] - x, target[1], target[2] - z},
                     {target[0] + x, target[1] + height * 1.0833, target[2] + z}};
            if (!room.valid()) return false;
            if (clear(room)) {
                type = Type::Climb;
            } else {
                room.max[1] = target[1] + height * .5;
                type = clear(room) && allowCrawl ? Type::Swooce : Type::Jump;
            }
            destination = target;
            duration = type == Type::Jump ? 3 : 10;
        }
        start = feet;
        direction = wall;
        return true;
    }

    [[nodiscard]] constexpr bool active(int tick) const noexcept {
        return type != Type::None && tick >= 0 && tick <= duration;
    }
    [[nodiscard]] constexpr bool swimPose(int tick) const noexcept {
        return type == Type::Swooce && tick >= 4 && active(tick);
    }

    // Only ClimbUp enforces a move point. Even the three-tick jump uses
    // the ten-tick cubic curve. Java switches to horizontal motion at 90%.
    [[nodiscard]] constexpr Vector point(int tick) const noexcept {
        if (type == Type::Castaway || !active(tick)) return start;
        float const t = static_cast<float>(tick) / 10.f;
        float const v = -2.f * t + 2.f;
        double const eased = t < .5f ? 4.f * t * t * t : 1.f - v * v * v / 2.f;
        if (type == Type::Jump || eased < .9)
            return {start[0], start[1] + (destination[1] - start[1]) * eased, start[2]};
        double const fraction = (eased - .9) / (1. - .9);
        return {start[0] + fraction * (destination[0] - start[0]),
                destination[1] + fraction * .0625,
                start[2] + fraction * (destination[2] - start[2])};
    }

    // Call explicitly on an early ClimbUp stop. Skip if gravity is unavailable.
    [[nodiscard]] Vector stopVelocity(Vector feet, Vector current, double gravity = .08) const noexcept {
        if (type == Type::Jump && std::isfinite(gravity) && std::isfinite(feet[1]))
            current[1] = std::sqrt(std::abs(2. * gravity * (destination[1] - feet[1] + .1)));
        return current;
    }

    [[nodiscard]] Vector velocity(int tick, Vector feet, Vector current, double gravity = .08) const noexcept {
        if (type == Type::Castaway && tick == 0) {
            auto const normal = direction.asVec();
            return {current[0] - normal[0] * .15, .3, current[2] - normal[2] * .15};
        }
        return tick == duration + 1 ? stopVelocity(feet, current, gravity) : current;
    }
};

} // namespace parcool
