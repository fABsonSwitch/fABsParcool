#include "Obstacle.h"
#include "Dive.h"
#include "mc/world/level/BlockPos.h"
#include "mc/world/level/block/Block.h"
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
bool diveClear(Player& player, bool inAir) noexcept {
    try {
        auto& world=player.getDimensionBlockSource();
        auto const& pos=player.getFeetPos();
        auto const& bounds=player.getAABB();
        BlockPos const start{int(std::floor(pos.x)),int(std::floor(pos.y)),int(std::floor(pos.z))};
        if (!world.hasChunksAt(start,0,false)) return false;
        std::vector<::AABB> hits;
        auto clear=[&](Box const& b) {
            ::AABB const search{point(b.min,false),point(b.max,true)};
            if (!world.hasChunksAt(search,false)) return false;
            hits.clear();
            world.fetchAABBs(hits,search,true);
            for (auto const& hit : hits)
                if (b.min[0]<hit.max.x && b.max[0]>hit.min.x && b.min[1]<hit.max.y &&
                    b.max[1]>hit.min.y && b.min[2]<hit.max.z && b.max[2]>hit.min.z) return false;
            return true;
        };
        auto cell=[&](Vector const& at,int below) {
            BlockPos const target{int(std::floor(at[0])),int(std::floor(at[1]-.5))-below,int(std::floor(at[2]))};
            if (!world.hasChunksAt(target,0,false)) return DiveCell::Other;
            auto const& block=world.getBlock(target);
            if (block.isAir()) return DiveCell::Air;
            auto const& id=block.getTypeName();
            return id=="minecraft:water" || id=="minecraft:flowing_water" ? DiveCell::Water : DiveCell::Other;
        };
        return diveSpace({pos.x,pos.y,pos.z},bounds.max.x-bounds.min.x,bounds.max.y-bounds.min.y,
                         player.getRotation().y,inAir,clear,cell);
    } catch (...) {
        return false;
    }
}
} // namespace parcool::obstacle
