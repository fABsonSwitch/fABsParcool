#pragma once

#include "Wall.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace parcool {

// ParCool 4.0.2.0 #21. Epic ParCool 21.1.0 maps this to LivingMotions.CLIMB.
struct PoleClimb {
    using Vector = obstacle::Vector;
    enum class Kind { None, Cross, VerticalChain };
    struct Block {
        Kind kind{};
        bool east{}, west{}, south{}, north{};
    };
    struct Frame {
        Wall::Direction direction{};
        Vector feet{};
        double velocityY{};
        float yaw{}, forward{}, left{};
        float width = .6f, height = 1.8f;
        bool held{}, allowed{}, leftWall{}; // HANG, skill/settings/conflicts, leave-from-wall event
    };

    bool doing{}, started{}, finished{};
    Wall::Direction direction{};
    Vector target{}; // Absolute feet position for collision-constrained movement while doing.

    void reset() noexcept { *this = PoleClimb{}; }

    // Query returns {} for missing/unloaded cells and outside build limits.
    template<class Query>
    bool step(Input const& in, Motion& motion, Frame const& f, Query&& query) {
        bool const ready = delay.tick(doing);
        if (f.leftWall) cooldown = 5;
        if (cooldown > 0) --cooldown;
        bool const active = in.enabled && in.standing && !in.inFluid && !in.swimming &&
                            !in.spectator && !in.flying && !in.fallFlying && !motion.exhausted &&
                            f.allowed && f.held && !cooldown && valid(f) &&
                            (doing || (ready && facingPole(f))) && checkPole(f, query);
        started = active && !doing;
        finished = doing && !active;
        doing = active;
        direction = doing ? f.direction : Wall::Direction{};
        target = doing ? position(f) : Vector{};
        if (doing) motion.consume(in, costs::pole_climb.working);
        return doing;
    }

private:
    StartDelay delay{};
    int cooldown{};

    static bool valid(Frame const& f) noexcept {
        auto const d = f.direction;
        if (d.protrusion || !(((d.x == 1 || d.x == -1) && !d.z) ||
                              ((d.z == 1 || d.z == -1) && !d.x))) return false;
        for (double v : f.feet)
            if (!std::isfinite(v)) return false;
        return std::isfinite(f.velocityY) && std::isfinite(f.yaw) && std::isfinite(f.forward) &&
               std::isfinite(f.left) && f.width > 0 && std::isfinite(f.width) &&
               f.height > 0 && f.height <= 32; // Sanity bound on player-height probes.
    }

    static bool facingPole(Frame const& f) noexcept {
        auto const look = Wall::aimFromYaw(f.yaw);
        return std::abs(f.velocityY) <= .4 &&
               f.direction.x * look[0] + f.direction.z * look[2] >= 1. / double(std::numbers::sqrt2_v<float>);
    }

    template<class Query>
    static bool checkPole(Frame const& f, Query& query) {
        auto const d = f.direction;
        double const reach = f.width * .5 + .1;
        double const x = std::floor(f.feet[0] + d.x * reach);
        double const y = std::floor(f.feet[1] + .1);
        double const z = std::floor(f.feet[2] + d.z * reach);
        constexpr int lo = (std::numeric_limits<int>::min)(), hi = (std::numeric_limits<int>::max)();
        if (x < lo || x > hi || z < lo || z > hi || y < lo || y + std::ceil(f.height) - 1 > hi)
            return false;
        Kind base{};
        for (int i = 0; float(i) < f.height; ++i) {
            Block const b = query(int(x), int(y) + i, int(z));
            if (!i) base = b.kind;
            if (b.kind != base) return false;
            if (base == Kind::VerticalChain) continue;
            // CrossCollisionBlock can have one arm per axis, never toward the player.
            if (base != Kind::Cross || (b.east && b.west) || (b.south && b.north) ||
                (b.east - b.west) * d.x < 0 || (b.south - b.north) * d.z < 0) return false;
        }
        return true;
    }

    // Vec3.yRot uses the Minecraft 65536-entry float sine table.
    static double table(float angle, bool cosine) noexcept {
        float const scaled = angle * 10430.378f + (cosine ? 16384.f : 0.f);
        int const index = int(std::clamp(double(scaled), -2147483648., 2147483647.)) & 65535;
        return float(std::sin(index * (2. * std::numbers::pi / 65536.)));
    }

    static Vector position(Frame const& f) noexcept {
        float const angle = float(-double(f.yaw) * (std::numbers::pi / 180.));
        double const s = table(angle, false), c = table(angle, true);
        double const x = f.left * c + f.forward * s, z = f.forward * c - f.left * s;
        auto const d = f.direction;
        Vector out{f.feet[0] + d.x * .01, f.feet[1] + (x * d.x + z * d.z) * .12, f.feet[2] + d.z * .01};
        double& side = out[d.x ? 2 : 0];
        side = (side + std::floor(side) + .5) * .5;
        return out;
    }
};

} // namespace parcool
