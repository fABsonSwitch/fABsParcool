#pragma once

#include "Wall.h"

namespace parcool {

// Action 22. The adapter resolves learning, the continuous key and conflicts
// with Grapple, ClimbUp, Vault, HangOn, PoleClimb, Dive, HorizontalWallRun
// and Castaway. A wall jump sends the leave-wall signal before this tick.
class SlideDown {
public:
    static constexpr int learningCost = 3;
    static constexpr int workingCost  = costs::slide_down.working;
    static constexpr double deceleration = .1;

    bool doing{}, started{}, finished{};
    Wall::Direction direction{};
    float beginningY{};
    double x{}, y{}, z{};

    constexpr void reset() noexcept { *this = SlideDown{}; }

    static constexpr double retention(float friction, double amount = deceleration) noexcept {
        return 1. - std::clamp(amount, 0., 1.) * (friction > .9f ? .5 : 1.);
    }

    // Sample the feet-level wall every eligible tick, even on continuation.
    // x/y/z is the requested SELF displacement, subject to native collision.
    // Java first zeros XZ and scales velocity Y. Its move-point supplier
    // then adds horizontal input and a wall correction exactly once.
    template<class Probe>
    void step(Input const& input, Motion& motion, bool held, bool leftWall, bool allowed,
              float forward, float left, float playerSpeed, Probe&& probe, double amount = deceleration) {
        bool const active = doing;
        bool const ready = delay.tick(active);
        if (leftWall) sinceCanceled = 0;
        if (sinceCanceled < 255) ++sinceCanceled;
        doing = started = false;
        finished = active;
        direction = {};
        x = y = z = 0;
        if (!input.enabled || !allowed || !held || !input.standing || input.onGround || input.inFluid
            || input.spectator || input.flying || input.fallFlying || motion.exhausted
            || sinceCanceled < 3 || (!active && !ready) || !std::isfinite(forward) || !std::isfinite(left)
            || !std::isfinite(playerSpeed) || playerSpeed < 0 || !std::isfinite(amount)) return;

        Wall::Frame const frame = probe();
        auto const d = frame.direction;
        if (!frame.loaded || !d || !std::isfinite(frame.velocity[1]) || frame.velocity[1] >= -1.e-4
            || !std::isfinite(frame.yaw) || !std::isfinite(frame.friction)) return;

        // Input.getMoveVector().scale(speed * .2f), followed by Vec3.yRot
        // using Java's Mth sine table indices, including truncation toward zero.
        float const scale = playerSpeed * .2f;
        float const dx = left * scale, dz = forward * scale;
        if (!std::isfinite(dx) || !std::isfinite(dz)) return;
        float const radians = float(-std::fmod(double(frame.yaw), 360.) * (std::numbers::pi / 180.));
        auto sine = [](float index) {
            return float(std::sin((int(index) & 65535) * (2. * std::numbers::pi / 65536.)));
        };
        double const s = sine(radians * 10430.378f);
        double const c = sine(radians * 10430.378f + 16384.f);
        double const u = dx*c + dz*s, v = dz*c - dx*s;
        if (d.protrusion) {
            // A convex corner permits input into either contacted face.
            x = d.x > 0 ? (std::max)(0.,u) : (std::min)(0.,u);
            z = d.z > 0 ? (std::max)(0.,v) : (std::min)(0.,v);
        } else if (d.x && d.z) {
            auto const wall = d.asVec();
            constexpr double cosine = 1.2246467991473532e-16f;
            double const tx = wall[0]*cosine + wall[2];
            double const tz = wall[2]*cosine - wall[0];
            double const along = tx*u + tz*v;
            x = tx*along;
            z = tz*along;
        } else {
            x = d.x*.2 + u;
            z = d.z*.2 + v;
        }
        y = frame.velocity[1] * retention(frame.friction, amount);
        direction = d;
        doing = true;
        started = !active;
        finished = false;
        if (started) beginningY = float(frame.velocity[1]);
        motion.consume(input, workingCost);
    }

    // Separate per-host state. Call start once for a new slide and tick
    // once per active, loaded host tick. The caller owns friction damage.
    struct Host {
        int remaining{}, cooldown{};
        constexpr void reset() noexcept { *this = Host{}; }

        void start(float initialY, float height) noexcept {
            remaining = 0;
            if (std::isfinite(initialY) && std::isfinite(height) && height > 0)
                remaining = int(std::clamp(5.5 * (-double(initialY) - 1.) / height, 0., 127.));
        }

        float tick(float& fallDistance, float friction, bool gloves, bool damageWithoutGlove = true,
                   double amount = deceleration) noexcept {
            if (!std::isfinite(fallDistance) || !std::isfinite(friction) || !std::isfinite(amount)) return 0;
            fallDistance *= float(retention(friction,amount));
            if (cooldown) { --cooldown; return 0; }
            if (!remaining) return 0;
            --remaining;
            if (!damageWithoutGlove || gloves) return 0;
            cooldown = 1;
            return .3f;
        }
    };

private:
    StartDelay delay;
    int sinceCanceled{};
};

} // namespace parcool
