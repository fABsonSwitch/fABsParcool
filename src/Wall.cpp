#include "Wall.h"

#include "mc/deps/vanilla_components/HorizontalCollisionFlagComponent.h"
#include "mc/world/actor/player/Player.h"
#include "mc/world/effect/MobEffectInstance.h"
#include "mc/world/level/BlockPos.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/phys/AABB.h"

#include <limits>
#include <vector>

namespace parcool {
namespace {
using obstacle::Box;
using obstacle::Vector;

::Vec3 outward(Vector const& p, float toward) noexcept {
    return {
        std::nextafter(float(p[0]), toward),
        std::nextafter(float(p[1]), toward),
        std::nextafter(float(p[2]), toward)
    };
}

bool overlap(Box const& b, ::AABB const& shape) {
    constexpr double e = 1.e-7;
    return b.min[0] < shape.max.x - e && b.max[0] > shape.min.x + e && b.min[1] < shape.max.y - e
        && b.max[1] > shape.min.y + e && b.min[2] < shape.max.z - e && b.max[2] > shape.min.z + e;
}

} // namespace

Wall::Frame Wall::sample(Player& player, bool tryRun, bool horizontal) {
    Wall::Frame frame;
    auto&       world = player.getDimensionBlockSource();
    auto const& box   = player.getAABB();
    Box const   body{
        {box.min.x, box.min.y, box.min.z},
        {box.max.x, box.max.y, box.max.z}
    };
    if (!body.valid()) return {};
    std::vector<::AABB> hits;
    auto                query = [&](Box const& bounds) {
        constexpr float inf = std::numeric_limits<float>::infinity();
        ::AABB const    search{outward(bounds.min, -inf), outward(bounds.max, inf)};
        hits.clear();
        world.fetchAABBs(hits, search, false);
    };
    auto occupied = [&](Box const& b) {
        for (auto const& hit : hits)
            if (overlap(b, hit)) return true;
        return false;
    };
    // Share one broad-phase query among the four to eight wall tests.
    Box bounds = body;
    for (int axis : {0, 2}) {
        double const d    = (body.max[axis] - body.min[axis]) * .25;
        bounds.min[axis] -= d;
        bounds.max[axis] += d;
    }
    query(bounds);
    frame.direction = Wall::adjacent(body, occupied);
    if (!frame.direction) return {};
    auto const       wall = frame.direction.asVec();
    auto const&      pos  = player.getPosition();
    // HorizontalWallRun samples friction beside the middle of the body.
    // Jump and vertical Run use the block beside the feet.
    Vector const center = horizontal
        ? Vector{(body.max[0]+body.min[0])*.5,(body.max[1]+body.min[1])*.5,(body.max[2]+body.min[2])*.5}
        : Vector{pos.x,box.min.y,pos.z};
    ::BlockPos const cell{
        int(std::floor(center[0] + wall[0])),
        int(std::floor(center[1])),
        int(std::floor(center[2] + wall[2]))
    };
    frame.loaded = world.hasChunksAt(cell, 0, false);
    if (!frame.loaded && !horizontal) return {};
    frame.friction       = frame.loaded ? float(world.getBlock(cell).getBlockType().mFriction) : 1.f;
    auto const& velocity = player.getPosDelta();
    frame.velocity       = {velocity.x, velocity.y, velocity.z};
    auto const rotation  = player.getRotation();
    frame.yaw            = rotation.y;
    if (horizontal) return frame;
    frame.pitch          = rotation.x;
    frame.headYaw        = player.getInterpolatedHeadRot(1.f);
    if (auto boost = player.getEffect(8u)) frame.power += .1f * (1 + boost->mAmplifier);
    if (tryRun) {
        if (auto collision = player.getEntityContext().tryGetComponent<::HorizontalCollisionFlagComponent>())
            frame.horizontalCollision = collision->mCollidedOnXAxis || collision->mCollidedOnZAxis;
        auto const view = player.getViewVector(1.f);
        frame.look      = {view.x, view.y, view.z};
        if (frame.horizontalCollision && frame.look[1] > 0.) {
            auto const above = frame.elevated(body, box.max.x - box.min.x);
            query(above);
            frame.clearAbove = !occupied(above);
        }
    }
    return frame;
}
void Wall::local(
    Player&            player,
    Input const&       input,
    Motion&            motion,
    SuperSprint const& sprint,
    bool               jumpDown,
    bool               takeoff,
    bool               allowJump,
    bool               allowRun,
    bool               runBlocked
) {
    step(input, motion, sprint, jumpDown, takeoff, allowJump, allowRun, runBlocked, [&](bool tryRun) {
        try {
            return sample(player, tryRun);
        } catch (...) {
            return Frame{};
        }
    });
    if (jumped) player.setFallDistance(0.f);
}
} // namespace parcool
