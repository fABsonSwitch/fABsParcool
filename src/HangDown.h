#pragma once

#include "Motion.h"
#include "Obstacle.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

namespace parcool {

// ParCool 4.0.2.0 action 20. Standing bounds determine bar reach. The
// player's current height (including crouching) determines the swing.
class HangDown {
public:
    using Vector = obstacle::Vector;
    using Box    = obstacle::Box;
    enum class Axis { None, X, Z };
    struct Bar {
        int    x{}, y{}, z{};
        Axis   axis = Axis::None;
        double yCollideDist{};
    };
    struct Frame {
        Vector feet{}, delta{}; // world position, actual position difference
        double vy{};            // velocity for the entry gate
        float  yaw{}, speed{}, height = 1.8f, forward{}, left{}, gravity = .08f;
        bool   held{}, jumpPressed{}, crouching{}, allowed = true, blocked{};
    };

    bool   doing{}, started{}, finished{}, jumpOff{}, moving{};
    float  angle{}, angularSpeed{};
    Axis   axis = Axis::None;
    double x{}, y{}, z{};

    constexpr void reset() noexcept { *this = HangDown{}; }

    // Both CrossCollisionBlock and WallBlock accept a single connection.
    // For walls, LOW and TALL are both connected.
    static constexpr Axis connected(bool north, bool south, bool east, bool west) noexcept {
        if ((north || south) == (east || west)) return Axis::None;
        return north || south ? Axis::Z : Axis::X;
    }

    // query(bounds) returns the collision boxes intersecting bounds.
    // axisAt(x,y,z) identifies the loaded block under the center line:
    // a non-full rotated pillar or end rod with a horizontal axis, or a
    // connected wall/cross block as above. All other blocks return None.
    template <class Query, class AxisAt>
    static std::optional<Bar> scan(Box body, Query&& query, AxisAt&& axisAt) {
        if (!body.valid()) return {};
        Vector const feet{(body.min[0] + body.max[0]) * .5, body.min[1], (body.min[2] + body.max[2]) * .5};
        double const height = body.max[1] - body.min[1];
        for (int i : {0, 2}) {
            body.min[i] += .001;
            body.max[i] -= .001;
        }
        if (!body.valid()) return {};
        auto&&       shapes = query(body.sweptBounds({0., 1., 0.}));
        double const up     = obstacle::sweep(body, {0., 1., 0.}, shapes)[1];
        if (std::abs(up - 1.) < 1.e-5) return {};
        auto cell = [](double v) {
            return int(std::clamp(
                std::floor(v),
                double(std::numeric_limits<int>::lowest()),
                double(std::numeric_limits<int>::max())
            ));
        };
        int const  bx = cell(feet[0]), by = cell(feet[1] + height + up + .1), bz = cell(feet[2]);
        Axis const found = axisAt(bx, by, bz);
        if (found == Axis::None) return {};
        return Bar{bx, by, bz, found, up};
    }

    // Call once per tick after Hang On. blocked covers Grapple, Climb Up,
    // Dive, Hang On and Pole Climb. The zero-cost action still checks
    // exhaustion. While moving, apply x/y/z as a collision-checked displacement.
    template <class Probe>
    void step(Input const& input, Motion const& motion, Frame const& f, Probe&& probe) {
        started = finished = moving = false;
        x = y = z = 0;
        if (doing) idle = 0;
        else if (idle < 7) ++idle;
        if (!input.enabled || input.spectator || input.flying || input.fallFlying || input.inFluid || input.onGround
            || motion.exhausted || !(input.standing || f.crouching) || !f.allowed || f.blocked || !valid(f)) {
            // A disabled adapter or another action taking control must
            // not apply a queued release to a different movement mode.
            finished = doing;
            doing = jumpOff = false;
            releaseTicks    = 0;
            return;
        }
        if (!doing && releaseTicks > idle) {
            releaseStep(f);
            return;
        }
        if (doing) {
            if (missing || !f.held || f.jumpPressed) {
                doing    = false;
                finished = true;
                beginRelease(f);
                releaseStep(f);
                return;
            }
            // canContinue latches this flag until the next successful start.
            if (std::abs(angularSpeed) > .15707964f) jumpOff = true;
        } else if (idle < 7 || !f.held || std::abs(f.vy) > .2) return;

        std::optional<Bar> const bar = probe();
        if (!doing) {
            if (!bar || bar->axis == Axis::None) return;
            doing = started   = true;
            axis              = bar->axis;
            jumpOff           = false;
            releaseTicks      = 0;
            auto const look   = obstacle::horizontal(f.yaw, 1.);
            int const  across = axis == Axis::X ? 2 : 0;
            angularSpeed      = float((look[across] > 0 ? f.delta[across] : -f.delta[across]) / f.height);
            angle             = 0;
        }
        // The working tick integrates the previous axis before adopting
        // the current block's axis. One probe suffices for the start tick.
        swing(f);
        missing = !bar || bar->axis == Axis::None;
        if (missing) return; // canContinue observes the lost bar next tick
        axis                 = bar->axis;
        float const  radians = float(-f.yaw * (std::numbers::pi / 180.));
        double const c = table(radians, true), s = table(radians, false);
        double const side = f.left * f.speed, forward = f.forward * f.speed;
        x      = axis == Axis::X ? side * c + forward * s : bar->x + .5 - f.feet[0];
        z      = axis == Axis::Z ? forward * c - side * s : bar->z + .5 - f.feet[2];
        y      = bar->yCollideDist - .1 + .01;
        moving = true;
    }

    float rotation(float t) const noexcept { return doing ? oldAngle + t * (angle - oldAngle) : angle; }
    float speedAt(float t) const noexcept { return doing ? oldSpeed + t * (angularSpeed - oldSpeed) : angularSpeed; }

private:
    int    idle{}, releaseTicks{};
    bool   missing{};
    float  oldAngle{}, oldSpeed{};
    Vector origin{}, offset{}, launch{};

    static bool valid(Frame const& f) noexcept {
        for (double v : f.feet)
            if (!std::isfinite(v)) return false;
        for (double v : f.delta)
            if (!std::isfinite(v)) return false;
        return f.height > 0 && std::isfinite(f.height) && std::isfinite(f.vy) && std::isfinite(f.yaw)
            && std::isfinite(f.speed) && std::isfinite(f.forward) && std::isfinite(f.left) && std::isfinite(f.gravity);
    }

    // Sample only the requested Minecraft Mth index instead of allocating
    // a separate 65,536-element lookup table in the adapter.
    static float table(float angle, bool cosine) noexcept {
        float const scaled = angle * 10430.378f + (cosine ? 16384.f : 0.f);
        int const   index  = int(std::clamp(double(scaled), -2147483648., 2147483647.)) & 65535;
        return float(std::sin(index * (2. * std::numbers::pi / 65536.)));
    }

    void swing(Frame const& f) noexcept {
        oldAngle               = angle;
        oldSpeed               = angularSpeed;
        auto const   look      = obstacle::horizontal(f.yaw, 1.);
        int const    across    = axis == Axis::X ? 2 : 0;
        float const  facing    = float(look[across]);
        float const  alignment = std::abs(facing);
        double const side      = across == 2 ? -look[0] : look[2];
        double const movement  = look[across] * f.forward + (side + look[across] * table(1.5707964f, true)) * f.left;
        float const  drive     = .02f * float(facing < 0 ? -movement : movement);
        float const  c = table(angle, true), s = table(angle, false);
        float const  force = (c * drive) * c + (s * drive - f.gravity) * s;
        angularSpeed       = (angularSpeed + force / f.height) * (alignment * .98f);
        angle              = alignment * (angle + angularSpeed);
        if (std::abs(angle) > 2.3561945f) {
            angle        = std::copysign(2.3561945f, angle);
            angularSpeed = 0;
        }
    }

    void beginRelease(Frame const& f) noexcept {
        int const    across = axis == Axis::X ? 2 : 0;
        double const sign   = obstacle::horizontal(f.yaw, 1.)[across] < 0 ? -1. : 1.;
        double const a      = std::clamp(angle, -.7853982f, .7853982f);
        double const s = std::sin(a), c = std::cos(a);
        origin         = f.feet;
        offset         = {0., .5 * f.height * (1. - c), 0.};
        offset[across] = sign * s;
        releaseTicks   = jumpOff ? 6 : 2;
        if (jumpOff) {
            double const power = 2. * f.height * angularSpeed;
            launch             = {0., std::abs(s) * power, 0.};
            launch[across]     = sign * c * 1.5 * power;
        }
    }

    void releaseStep(Frame const& f) noexcept {
        double const t     = double(idle + 1) / releaseTicks;
        auto         delta = [&](int i) {
            double const shift = jumpOff ? offset[i] + launch[i] * t : offset[i] * t;
            return origin[i] + shift - f.feet[i];
        };
        x      = delta(0);
        y      = delta(1);
        z      = delta(2);
        moving = true;
    }
};
} // namespace parcool
