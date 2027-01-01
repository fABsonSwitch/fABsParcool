#pragma once

#include "Obstacle.h"
#include "SuperSprint.h"

#include <algorithm>
#include <cmath>

namespace parcool {

// Action 7. Super Sprint owns the active lifetime. There is no Vault key.
class Vault {
public:
    enum class Type { Forward, Left, Right };
    struct Frame {
        obstacle::Box    body;
        obstacle::Vector position;
        double           dx, dz; // movement over the last tick, before friction
        float            speed, width, stepHeight;
    };

    bool   doing = false, started = false, finished = false;
    bool   yielded = false; // A grab took over. The action only runs out its time.
    int    doingTick = 0, duration = 0;
    double x = 0, y = 0, z = 0;
    float  height = 0;
    Type   type   = Type::Forward;

    constexpr void reset() noexcept { *this = Vault{}; }

    // Call immediately after Super Sprint. Apply x/y/z as the next SELF
    // movement while doing. Leave collision and friction to the engine.
    void local(Player&, Input const&, Motion&, SuperSprint const&, obstacle::Vector const& moved, float playerSpeed, int random8,
               bool allowVault);

    // Sweep receives a narrowed, raised box and the desired displacement.
    // It returns the displacement after clipping or throws on query failure.
    template <class Sweep>
    void step(
        Input const&       input,
        Motion&            motion,
        SuperSprint const& sprint,
        Frame const&       frame,
        int                random8,
        bool               allowVault,
        Sweep&&            sweep
    ) {
        bool const wasDoing  = doing;
        bool const active    = doing && sprint.doing; // parent.finish() runs before this tick
        bool const ready     = delay.tick(active);
        doingTick            = active ? doingTick + 1 : 0;
        bool const permitted = input.enabled && allowVault && sprint.doing && input.standing && !motion.exhausted
                            && !input.inFluid && !input.fallFlying && !input.flying && !input.spectator
                            && frame.body.valid() && std::isfinite(frame.position[0])
                            && std::isfinite(frame.position[1]) && std::isfinite(frame.position[2]);
        started              = permitted && ready && canStart(frame, random8, sweep);
        doing                = started || (permitted && active && doingTick < duration);
        finished             = wasDoing && !doing;
        x = y = z = 0;
        if (!doing) return;
        if (started) {
            motion.consume(input, costs::vault.start);
            start = frame.position;
            yielded = false;
        }
        // Vault's point supplier eases only the vertical component.
        // Horizontal progress deliberately exceeds 1 while crossing.
        int const   t     = doingTick + 1;
        int const   rise  = static_cast<int>(std::ceil(duration * 0.35));
        float const ratio = float(t) / float(rise);
        float const quad  = t <= rise + 3 ? 1.f - std::min(1.f, ratio * 1.5f)
                                          : 0.5f * float(t - (rise + 3)) / float(duration - (rise + 3));
        x                 = (start[0] + travel[0] * ratio) - frame.position[0];
        y                 = (start[1] + height * (1.f - quad * quad)) - frame.position[1];
        z                 = (start[2] + travel[2] * ratio) - frame.position[2];
    }

private:
    StartDelay       delay;
    obstacle::Vector start{}, travel{};

    static constexpr double           square(double v) noexcept { return v * v; }
    static constexpr double           length2(obstacle::Vector v) noexcept { return square(v[0]) + square(v[2]); }
    static constexpr obstacle::Vector scale(obstacle::Vector v, double n) noexcept { return {v[0] * n, 0, v[2] * n}; }
    static obstacle::Vector           normalize(obstacle::Vector v) noexcept {
        double const n = std::sqrt(length2(v));
        return n < 1.e-4 ? obstacle::Vector{} : obstacle::Vector{v[0] / n, 0, v[2] / n};
    }
    static Type choose(obstacle::Vector path, int random8) noexcept {
        auto const   unit = normalize(path);
        double const a = unit[0], b = unit[2];
        if ((std::abs(a) > .9848 || std::abs(a) < .1736) && random8 != 0) return Type::Forward;
        bool const right = b > 0 ? b < a || (a < 0 && -a < b) : a < b || (a > 0 && -a > b);
        return right ? Type::Right : Type::Left;
    }

    template <class Sweep>
    bool canStart(Frame const& f, int random8, Sweep& sweep) {
        if (!std::isfinite(f.speed) || f.speed <= 0 || !std::isfinite(f.width) || f.width <= 0
            || !std::isfinite(f.stepHeight) || f.stepHeight < 0 || !std::isfinite(f.dx) || !std::isfinite(f.dz))
            return false;
        // EntityUtil.getHorizontalMaximumDeltaMovementValue uses float
        // even though Vault subsequently performs its sweeps in double.
        constexpr float        friction     = .6f;
        float const            acceleration = f.speed * (.216f / (friction * friction * friction));
        double const           maximum      = (.91f * friction) * (acceleration / (1.f - .91f * friction));
        obstacle::Vector const movement{f.dx, 0, f.dz};
        if (length2(movement) < square(maximum * .625)) return false;
        auto const path     = scale(normalize(movement), maximum * 1.8);
        int const  ticks    = std::max(5, static_cast<int>(9. / std::max(1., f.speed / .7)));
        auto const nearPath = scale(path, ticks * .4);
        auto const farPath  = scale(path, ticks);
        auto       body     = f.body;
        for (int i : {0, 2}) {
            double const inset  = (body.max[i] - body.min[i]) * .25;
            body.min[i]        += inset;
            body.max[i]        -= inset;
        }
        auto clip = [&](double h, obstacle::Vector pathToCheck) {
            auto box    = body;
            box.min[1] += h;
            box.max[1] += h;
            if (length2(pathToCheck) < 1.e-4) return obstacle::Vector{};
            return sweep(box, pathToCheck);
        };
        auto changed  = [](auto a, auto b) { return std::abs(a[0] - b[0]) > 1.e-4 || std::abs(a[2] - b[2]) > 1.e-4; };
        auto distance = clip(f.stepHeight, nearPath);
        if (!changed(distance, nearPath)) return false;
        double const bodyHeight = body.max[1] - body.min[1];
        double       lift       = bodyHeight * .5611111111111111;
        if (changed(clip(lift, farPath), farPath)) {
            lift = bodyHeight * .8388888888888889;
            if (changed(clip(lift, farPath), farPath)) return false;
        }
        if (length2(distance) < square(f.width * 1.5)) distance = scale(normalize(distance), f.width * 1.5);
        travel   = scale(distance, 1.5);
        height   = static_cast<float>(lift);
        duration = ticks;
        type     = choose(nearPath, random8);
        return true;
    }
};

} // namespace parcool
