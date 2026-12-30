#include "BarAdapter.h"

#include "mc/client/player/LocalPlayer.h"
#include "mc/deps/nbt/CompoundTag.h"
#include "mc/world/level/BlockPos.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/phys/AABB.h"

#include <cmath>
#include <limits>
#include <string_view>
#include <vector>

namespace parcool::bar {
namespace {
using obstacle::Box;
using obstacle::Vector;
using Axis = HangDown::Axis;
using Kind = PoleClimb::Kind;

bool loaded(BlockSource& world, BlockPos const& cell) {
    return cell.y >= world.getMinHeight() && cell.y < world.getMaxHeight() && world.hasChunksAt(cell, 0, false);
}

// Some Bedrock permutations store the axis in an altered state collection.
// Read the named serialized value instead of relying on data-bit offsets.
template <class T>
T const* state(Block const& block, std::string_view key) {
    auto const& root   = block.mSerializationId->mTags;
    auto const  states = root.find("states");
    if (states == root.end() || !states->second.hold<CompoundTag>()) return nullptr;
    auto const& values = states->second.get<CompoundTag>().mTags;
    auto const  entry  = values.find(key);
    if (entry == values.end() || !entry->second.hold<T>()) return nullptr;
    return &entry->second.get<T>();
}

bool chain(std::string_view id) { return id == "minecraft:chain" || id == "minecraft:iron_chain"; }

// Chains and end rods have a single long axis. This also handles
// permutations whose serialized state omits a default pillar_axis.
char longAxis(AABB const& shape) {
    float const dx = shape.max.x - shape.min.x, dy = shape.max.y - shape.min.y, dz = shape.max.z - shape.min.z;
    if (dx <= 0 || dy <= 0 || dz <= 0 || (dx >= 1 && dy >= 1 && dz >= 1)) return 0;
    if (dx > dy && dx > dz) return 'x';
    if (dz > dy && dz > dx) return 'z';
    if (dy > dx && dy > dz) return 'y';
    return 0;
}

bool cross(Block const& block) {
    auto const& type = block.getBlockType();
    return !block.hasProperty(BlockProperty::FenceGate) && !type.isWallBlock()
        && (type.isFenceBlock() || type.isThinFenceBlock());
}

// Java's CrossCollisionBlock exposes one bit per connected face. Bedrock
// resolves those arms in the block's own collision shapes. Querying all
// shapes in the surrounding world would also count the neighboring blocks.
PoleClimb::Block connections(BlockSource& world, BlockPos const& cell, Block const& block) {
    std::vector<AABB> parts;
    float const       x = float(cell.x), y = float(cell.y), z = float(cell.z);
    AABB const        bounds{
        {x,       y,       z      },
        {x + 1.f, y + 1.f, z + 1.f}
    };
    block.getBlockType().addCollisionShapes(block, world, cell, &bounds, parts, {});
    PoleClimb::Block result{};
    for (auto const& part : parts) {
        if (part.min.x >= part.max.x || part.min.z >= part.max.z || part.min.y >= part.max.y) continue;
        result.kind   = Kind::Cross;
        result.east  |= part.max.x >= x + 1.f;
        result.west  |= part.min.x <= x;
        result.south |= part.max.z >= z + 1.f;
        result.north |= part.min.z <= z;
    }
    return result;
}

Axis axisAt(BlockSource& world, int x, int y, int z) {
    BlockPos const cell{x, y, z};
    if (!loaded(world, cell)) return Axis::None;
    auto const& block = world.getBlock(cell);
    auto const& type  = block.getBlockType();
    if (type.isWallBlock() || cross(block)) {
        auto const c = connections(world, cell, block);
        return HangDown::connected(c.north, c.south, c.east, c.west);
    }
    auto const* pillar = state<StringTag>(block, "pillar_axis");
    auto const& id     = block.getTypeName();
    bool const  rod    = id == "minecraft:end_rod";
    if (!rod && !pillar && !chain(id)) return Axis::None;
    auto const  shape = type.getCollisionShape(block, world, cell, {});
    float const dx = shape.max.x - shape.min.x, dy = shape.max.y - shape.min.y, dz = shape.max.z - shape.min.z;
    if (dx <= 0 || dy <= 0 || dz <= 0 || (dx >= 1 && dy >= 1 && dz >= 1)) return Axis::None;
    if (rod || !pillar) {
        char const axis = longAxis(shape);
        if (axis == 'x') return Axis::X;
        if (axis == 'z') return Axis::Z;
    } else {
        if (*pillar == "x") return Axis::X;
        if (*pillar == "z") return Axis::Z;
    }
    return Axis::None;
}

Vec3 point(Vector const& p, float toward) {
    return {
        std::nextafter(float(p[0]), toward),
        std::nextafter(float(p[1]), toward),
        std::nextafter(float(p[2]), toward)
    };
}
} // namespace

std::optional<HangDown::Bar> scan(LocalPlayer& player) noexcept {
    try {
        auto&       world = player.getDimensionBlockSource();
        auto const& box   = player.getAABB();
        Box const   standing{
            {box.min.x, box.min.y,                        box.min.z},
            {box.max.x, double(box.min.y) + double(1.8f), box.max.z}
        };
        auto collect = [&](Box const& bounds) {
            constexpr float   inf = std::numeric_limits<float>::infinity();
            AABB const        search{point(bounds.min, -inf), point(bounds.max, inf)};
            std::vector<AABB> hits;
            world.fetchAABBs(hits, search, false);
            std::vector<Box> shapes;
            shapes.reserve(hits.size());
            for (auto const& b : hits) {
                Box const hit{
                    {b.min.x, b.min.y, b.min.z},
                    {b.max.x, b.max.y, b.max.z}
                };
                if (hit.valid()) shapes.push_back(hit);
            }
            return shapes;
        };
        return HangDown::scan(standing, collect, [&](int x, int y, int z) { return axisAt(world, x, y, z); });
    } catch (...) {
        return {};
    }
}

PoleClimb::Block query(LocalPlayer& player, int x, int y, int z) noexcept {
    try {
        auto&          world = player.getDimensionBlockSource();
        BlockPos const cell{x, y, z};
        if (!loaded(world, cell)) return {};
        auto const& block = world.getBlock(cell);
        if (cross(block)) return connections(world, cell, block);
        if (chain(block.getTypeName())) {
            auto const* axis = state<StringTag>(block, "pillar_axis");
            if (axis ? *axis == "y" : longAxis(block.getBlockType().getCollisionShape(block, world, cell, {})) == 'y')
                return {Kind::VerticalChain};
        }
        return {};
    } catch (...) {
        return {};
    }
}
} // namespace parcool::bar
