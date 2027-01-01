#pragma once

#include "Obstacle.h"
#include "SuperSprint.h"

#include <algorithm>
#include <cmath>

namespace parcool {

// Wall Jump (2) and vertical Wall Run (4) are instantaneous and share
// AdditionalProperties.getDefaultWallInteraction for the current tick.
class Wall {
public:
    struct Direction {
        int                        x = 0, z = 0;
        bool                       protrusion = false;
        explicit constexpr         operator bool() const noexcept { return x != 0 || z != 0; }
        constexpr obstacle::Vector asVec() const noexcept {
            // Java evaluates 1 / Mth.sqrt(2) at float precision.
            double const n = x && z ? .7071067690849304 : 1.;
            return {x * n, 0, z * n};
        }
    };
    struct Frame {
        Direction        direction;
        obstacle::Vector velocity{};
        obstacle::Vector look{};
        float            yaw = 0, headYaw = 0, pitch = 0;
        float            power               = .42f;
        float            friction            = .6f;
        double           gravity             = .08;
        bool             horizontalCollision = false;
        bool             clearAbove          = true;
        bool             loaded              = true;

        double        jumpHeight() const noexcept { return double(power * power) / (2.1 * gravity); }
        obstacle::Box elevated(obstacle::Box body, float width) const noexcept {
            auto offset  = direction.asVec();
            offset[0]   *= width * .5;
            offset[1]    = jumpHeight() * 3.;
            offset[2]   *= width * .5;
            for (int i = 0; i < 3; ++i) {
                body.min[i] += offset[i];
                body.max[i] += offset[i];
            }
            return body;
        }
    };

    bool           jumped = false, ran = false, mirrored = false;
    double         x = 0, y = 0, z = 0;
    constexpr void reset() noexcept { *this = Wall{}; }

    static Frame sample(Player& player, bool tryRun, bool horizontal = false);
    static obstacle::Vector aimFromYaw(float yaw) noexcept {
        auto aim = obstacle::horizontal(yaw, 1.);
        // The Windows CRT rounds sin and cos of ±45° to equal magnitudes.
        // Java sin(π/4) is one ULP smaller. A zero dot or cross changes
        // the reflection and side of an oblique jump or run.
        if (std::abs(yaw) == 45.f) {
            aim[0] = std::copysign(1. / std::numbers::sqrt2, -yaw);
            aim[2] = .5 * std::numbers::sqrt2;
        }
        return aim;
    }

    // Test axis-aligned expansions first. Only an unresolved interaction
    // tests the four diagonal expansions for a protruding corner.
    template <class Occupied>
    static Direction adjacent(obstacle::Box body, Occupied&& occupied) {
        if (!body.valid()) return {};
        double const dx  = (body.max[0] - body.min[0]) * .25;
        double const dz  = (body.max[2] - body.min[2]) * .25;
        auto         hit = [&](int a, int b) { return int(occupied(body.sweptBounds({a * dx, 0, b * dz}))); };
        int const    a   = hit(1, 0) - hit(-1, 0);
        int const    b   = hit(0, 1) - hit(0, -1);
        if (a || b) return {a, b};
        int const same = hit(1, 1) - hit(-1, -1);
        if (same) return {same, same, true};
        int const opposite = hit(1, -1) - hit(-1, 1);
        if (opposite) return {opposite, -opposite, true};
        return {};
    }

    void local(
        Player&,
        Input const&,
        Motion&,
        SuperSprint const&,
        bool jumpDown,
        bool takeoff,
        bool allowJump,
        bool allowRun,
        bool runBlocked
    );

    // Step before the current Super Sprint update. A real jump notifies
    // WallRun.onJump before onTickInLocalClient increments tickAfterJump.
    template <class Probe>
    void step(
        Input const&       input,
        Motion&            motion,
        SuperSprint const& sprint,
        bool               jumpDown,
        bool               takeoff,
        bool               allowJump,
        bool               allowRun,
        bool               runBlocked,
        Probe&&            probe
    ) {
        jumped = ran = mirrored = false;
        x = y = z          = 0;
        bool const pressed = jumpDown && !held;
        held               = jumpDown;
        if (input.onGround || grounded) airTicks = 0;
        else if (airTicks < 4) ++airTicks;
        grounded = input.onGround;
        if (takeoff) afterJump = 0;
        if (afterJump < 13) ++afterJump;
        if (sinceRun < 20) ++sinceRun;
        if (!input.enabled || input.spectator || input.inFluid || input.onGround || input.flying || input.fallFlying
            || !input.standing || motion.exhausted)
            return;
        bool const tryJump = allowJump && pressed && airTicks >= 4;
        bool const tryRun =
            allowRun && !runBlocked && jumpDown && sprint.doing && sinceRun >= 20 && afterJump >= 4 && afterJump <= 12;
        if (!tryJump && !tryRun) return;
        Frame const f = probe(tryRun);
        if (!f.direction || !f.loaded || !std::isfinite(f.power) || !std::isfinite(f.friction)
            || !std::isfinite(f.pitch) || !std::isfinite(f.yaw) || !std::isfinite(f.headYaw))
            return;
        for (double v : f.velocity)
            if (!std::isfinite(v)) return;
        auto const wall = f.direction.asVec();
        auto const aim  = aimFromYaw(f.yaw);
        double const dot  = aim[0] * wall[0] + aim[2] * wall[2];
        double const grip = f.friction > .9f ? .5 : 1.;
        if (tryJump && dot <= .7071) {
            float const  degrees = -80.f + std::clamp((f.pitch + 35.f) / 35.f, 0.f, 1.f) * 10.f;
            double const angle   = degrees * (std::numbers::pi / 180.);
            auto         impulse = obstacle::horizontal(f.headYaw, std::cos(angle));
            impulse[1]           = -std::sin(angle);
            for (double& component : impulse) component *= f.power;
            if (dot > 0.) {
                // Reflect about the actual normal, including the float
                // rounding of oblique directions in the denominator.
                double const projection =
                    (impulse[0] * wall[0] + impulse[2] * wall[2]) / (wall[0] * wall[0] + wall[2] * wall[2]);
                for (int i : {0, 2}) impulse[i] -= wall[i] * (2. * projection);
            }
            x        = f.velocity[0] + (impulse[0] - wall[0] * .12);
            z        = f.velocity[2] + (impulse[2] - wall[2] * .12);
            y        = (f.velocity[1] > impulse[1] ? f.velocity[1] + impulse[1] : impulse[1]) * grip;
            mirrored = aim[2] * wall[0] - aim[0] * wall[2] >= 0.;
            jumped   = true;
        } else if (tryRun && f.horizontalCollision && f.look[1] > 0. && f.gravity > 0. && std::isfinite(f.gravity)) {
            double const length = std::sqrt(f.look[0] * f.look[0] + f.look[2] * f.look[2]);
            if (length < 1.e-4) return;
            double const alignment = wall[0] * (f.look[0] / length) + wall[2] * (f.look[2] / length);
            if (!(alignment > 1. / std::numbers::sqrt2_v<float>)) return;
            x        = f.velocity[0];
            z        = f.velocity[2];
            y        = 1.5 * std::sqrt(f.jumpHeight() * (f.clearAbove ? 1. : 2.) * f.gravity) * grip;
            sinceRun = 0;
            ran      = true;
        }
        if (ran || jumped) motion.consume(input, ran ? costs::wall_run.start : costs::wall_jump.start);
    }

private:
    bool held = true, grounded = false;
    int  airTicks = 0, afterJump = 0, sinceRun = 20;
};
} // namespace parcool
