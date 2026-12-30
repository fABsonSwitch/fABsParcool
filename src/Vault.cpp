#include "Vault.h"

#include "mc/world/actor/player/Player.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/phys/AABB.h"

#include <limits>
#include <vector>

namespace parcool {
namespace {
obstacle::Box boxOf(::AABB const& b) noexcept {
    return {
        {b.min.x, b.min.y, b.min.z},
        {b.max.x, b.max.y, b.max.z}
    };
}

// Native queries take float coordinates. Expand the broad phase by one
// representable value so a grazing shape survives the conversion.
::Vec3 outward(obstacle::Vector const& p, float toward) noexcept {
    return {
        std::nextafter(float(p[0]), toward),
        std::nextafter(float(p[1]), toward),
        std::nextafter(float(p[2]), toward)
    };
}
} // namespace

void Vault::local(
    Player&            player,
    Input const&       input,
    Motion&            motion,
    SuperSprint const& sprint,
    float              playerSpeed,
    int                random8,
    bool               allowVault
) {
    try {
        Frame frame{};
        if (allowVault && input.enabled && sprint.doing) {
            auto const& pos  = player.getPosition();
            auto const& prev = *player.mBuiltInComponents->mStateVectorComponent->mPosPrev;
            frame.body       = boxOf(player.getAABB());
            frame.position   = {pos.x, pos.y, pos.z};
            frame.dx         = double(pos.x) - prev.x;
            frame.dz         = double(pos.z) - prev.z;
            // Limit broad-phase work for extreme or invalid modifiers.
            // Even at speed 2 the longest sweep is under 22 blocks.
            frame.speed      = playerSpeed <= 2.f ? playerSpeed : 0.f;
            frame.width      = float(frame.body.max[0] - frame.body.min[0]);
            frame.stepHeight = player.getMaxAutoStep();
            // A teleport must not pull the player towards an old move point.
            for (unsigned i = 0; i < 3; ++i)
                if (doing && std::abs(frame.position[i] - start[i]) > 32.) allowVault = false;
        }
        std::vector<::AABB>        hits;
        std::vector<obstacle::Box> shapes;
        auto                       sweep = [&](obstacle::Box body, obstacle::Vector delta) {
            auto const bounds = body.sweptBounds(delta);
            if (!bounds.valid()) return delta;
            constexpr float inf = std::numeric_limits<float>::infinity();
            ::AABB const    search{outward(bounds.min, -inf), outward(bounds.max, inf)};
            hits.clear();
            shapes.clear();
            player.getDimensionBlockSource().fetchAABBs(hits, search, true);
            shapes.reserve(hits.size());
            for (auto const& hit : hits) {
                auto const shape = boxOf(hit);
                if (shape.valid()) shapes.push_back(shape);
            }
            return obstacle::sweep(body, delta, shapes);
        };
        step(input, motion, sprint, frame, random8, allowVault, sweep);
    } catch (...) {
        reset();
    }
}
} // namespace parcool
