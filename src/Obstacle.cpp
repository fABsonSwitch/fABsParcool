#include "Obstacle.h"
#include "TrickJump.h"

#include "mc/world/actor/player/Player.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/phys/AABB.h"

#include <limits>
#include <vector>

namespace parcool::obstacle {
namespace {
Box readBox(::AABB const& b) noexcept {
    return {{b.min.x, b.min.y, b.min.z}, {b.max.x, b.max.y, b.max.z}};
}

::Vec3 point(Vector const& p, bool upper) noexcept {
    auto rounded = [upper](double value) {
        float const n = static_cast<float>(value);
        // Round outward if the native float would drop a grazing shape.
        constexpr auto inf = std::numeric_limits<float>::infinity();
        if (upper && n < value) return std::nextafter(n, inf);
        if (!upper && n > value) return std::nextafter(n, -inf);
        return n;
    };
    return {rounded(p[0]), rounded(p[1]), rounded(p[2])};
}
} // namespace

bool trickClear(Player& player) noexcept {
    try {
        auto const body = readBox(player.getAABB()).inset(TrickJump::inset);
        auto const delta = horizontal(player.getRotation().y, TrickJump::sweepLength);
        auto const bounds = body.sweptBounds(delta);
        if (!body.valid() || !bounds.valid()) return false;

        // Only the broad phase uses native floats. Keep the 0.1 inset and
        // comparison against the clipped displacement in double precision.
        ::AABB const search{point(bounds.min, false), point(bounds.max, true)};
        std::vector<::AABB> hits;
        player.getDimensionBlockSource().fetchAABBs(hits, search, true);
        std::vector<Box> shapes;
        shapes.reserve(hits.size());
        for (auto const& hit : hits) {
            auto const shape = readBox(hit);
            if (shape.valid()) shapes.push_back(shape);
        }
        auto const clipped = sweep(body, delta, shapes);
        return TrickJump::isPathClear(delta[0], delta[2], clipped[0], clipped[2]);
    } catch (...) {
        return false;
    }
}
} // namespace parcool::obstacle
