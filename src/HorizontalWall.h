#pragma once

#include "Wall.h"

namespace parcool {

class HorizontalWall {
public:
    static constexpr int duration = 20;
    bool doing{}, mirrored{};
    float yaw{};
    double x{}, y{}, z{};
    int doingTick{};
    struct Effect {
        double pullX{}, pullZ{};
        int age{};
        bool slippery{};

        double vertical(double velocity) const noexcept {
            if (slippery) return velocity;
            if (age < duration) return (std::max)(0., velocity);
            return velocity * (std::min)(1., double(age - duration) / duration);
        }
    } effect;

    constexpr void reset() noexcept { *this = HorizontalWall{}; }

    template<class Probe>
    void step(Input const& input, Motion& motion, SuperSprint const& sprint, bool held,
              bool leftWall, bool allowed, Probe&& probe) {
        bool const active = doing && sprint.doing;
        bool const ready = delay.tick(active);
        doingTick = active ? doingTick + 1 : 0;
        doing = false;
        if (leftWall) sinceCanceled = 0;
        if (sinceCanceled < 255) ++sinceCanceled;
        if (!input.enabled || !allowed || !sprint.doing || !held || !input.standing || input.onGround
            || input.inFluid || input.spectator || input.flying || input.fallFlying || motion.exhausted
            || sinceCanceled < 3 || (!active && !ready))
            return;

        Wall::Frame const f = probe();
        if (!f.direction || !std::isfinite(f.yaw) || !std::isfinite(f.friction)) return;
        for (double v : f.velocity)
            if (!std::isfinite(v)) return;
        auto const wall = f.direction.asVec();
        auto const aim = Wall::aimFromYaw(f.yaw);
        bool const left = aim[2] * wall[0] - aim[0] * wall[2] < 0.;
        // Only the initial approach tests the angle. A corner is valid
        // while the wall remains on the same side of the player.
        if (active ? left == mirrored : std::abs(aim[0]*wall[0] + aim[2]*wall[2]) > .7071) return;
        mirrored = !left;
        double const sign = left ? 1. : -1.;
        yaw = float(std::atan2(-sign * wall[2], -sign * wall[0]) * (180. / std::numbers::pi));

        effect = {wall[0] / 16., wall[2] / 16., doingTick, double(f.friction) > .9};
        x = f.velocity[0] + effect.pullX;
        z = f.velocity[2] + effect.pullZ;
        y = effect.vertical(f.velocity[1]);
        doing = true;
        motion.consume(input, costs::horizontal_wall_run.working);
    }

private:
    StartDelay delay;
    int sinceCanceled{};
};

} // namespace parcool
