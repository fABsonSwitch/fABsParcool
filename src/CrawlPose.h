#pragma once
// The prone pose itself, shared by both sides of a local world and the
// dedicated server.
#include "mc/deps/shared_types/v1_26_20/block/MaterialType.h"
#include "mc/deps/ecs/WeakEntityRef.h"
#include "mc/deps/vanilla_components/AABBShapeComponent.h"
#include "mc/entity/components/PlayerInputRequestComponent.h"
#include "mc/legacy/ActorRuntimeID.h"
#include "mc/world/actor/player/Player.h"
#include "mc/world/actor/provider/SynchedActorDataAccess.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/phys/AABB.h"

#include <cmath>
#include <cstdint>
#include <vector>

namespace parcool::crawl {
namespace {
struct Pose {
    bool flag{};
    bool resized{};
    bool physical{};
    bool pending() const noexcept { return flag || resized; }
};
struct Room {
    bool crouch{};
    bool stand{};
};

Room clearance(Player& p) {
    // The input system already has the shape tests on the predicting side.
    // A server without that component needs a fresh block collision query.
    if (auto request = p.getEntityContext().tryGetComponent<::PlayerInputRequestComponent>()) {
        if (request->mUnblockedToStand) return {true, true};
        if (request->mUnblockedToSneak) return {true, false};
        if (request->mUnblockedToCrawl) return {};
    }
    auto box = p.getAABB();
    float const feet = box.min.y;
    box.min.y += .001f;
    box.max.y = feet + 1.799f;
    std::vector<::AABB> shapes;
    p.getDimensionBlockSource().fetchAABBs(shapes, box, true);
    bool stand = true;
    for (auto const& shape : shapes) {
        if (!box.intersects(shape)) continue;
        stand = false;
        if (shape.min.y < feet + 1.499f) return {};
    }
    return {true, stand};
}

bool eligible(Player& p) {
    return p.isAlive() && !p.isSpectator() && !p.isFlying() && !p.isGliding() && !p.getVehicle()
        && !p.isSleeping() && !p.isSwimming() && !p.isInWater()
        && !::Actor::isInLiquid(::SharedTypes::v1_26_20::MaterialType::Lava,
                                p.getDimensionBlockSource(), p.getAABB(), {});
}

bool nearHeight(float value, float expected) {
    return std::abs(value - expected) <= .001f;
}

bool lowBox(Actor const& p) {
    auto const& box = p.getAABB();
    return nearHeight(box.max.y - box.min.y, .6f);
}

// Bedrock can leave a standing collision box even with the crawl flag set.
// Only resize ordinary player dimensions through the engine's size setter.
// The two simulations can accept or replace the pose independently.
void apply(Player& p, bool held, Pose& pose) {
    pose.physical = false;
    if (!held && !pose.pending()) return;
    auto const& dimensions = *p.mBuiltInComponents->mAABBShapeComponent->mBBDim;
    float const width = dimensions.x;
    float const height = dimensions.y;
    bool const stock = nearHeight(width, .6f);
    if (!p.isCrawling()) pose.flag = false;
    if (!stock || !nearHeight(height, .6f)) pose.resized = false;
    if (held) {
        if (!stock || !(nearHeight(height, 1.8f) || nearHeight(height, 1.5f) || nearHeight(height, .6f)))
            return;
        if (p.isSprinting()) p.setSprinting(false);
        if (!p.isCrawling()) {
            ::SynchedActorDataAccess::setActorFlag(p.getEntityContext(), ::ActorFlags::Crawling, true);
            pose.flag = p.isCrawling();
        }
        if (p.isCrawling() && !lowBox(p) && !nearHeight(height, .6f)) {
            p.synchronousSetSize(width, .6f);
            pose.resized = nearHeight(dimensions.y, .6f);
        }
        pose.physical = p.isCrawling() && lowBox(p);
        return;
    }
    if (!pose.pending()) return;
    bool const nativePose = p.isSwimming() || p.isGliding() || p.isSleeping();
    // Never raise the player into a ceiling. Let the native sneak transition
    // take over under a slab, or wait until the standing pose is safe.
    if (p.isAlive() && !nativePose && !p.isSpectator() && !p.getVehicle()) {
        auto const room = clearance(p);
        if (!room.stand && !(room.crouch && p.isSneaking())) {
            pose.physical = p.isCrawling() && lowBox(p);
            return;
        }
    }
    if (pose.flag) {
        ::SynchedActorDataAccess::setActorFlag(p.getEntityContext(), ::ActorFlags::Crawling, false);
        pose.flag = p.isCrawling();
    }
    if (pose.resized && !nativePose && nearHeight(dimensions.y, .6f)) {
        p.synchronousSetSize(width, p.isSneaking() ? 1.5f : 1.8f);
        pose.resized = nearHeight(dimensions.y, .6f);
    } else {
        pose.resized = false;
    }
}

// Bedrock may apply a native StopCrawling between normalTick and movement.
// Keep only a weak entity handle across ticks. The shape address is a
// cheap identity check, never dereferenced after the callback.
struct Target {
    ::WeakEntityRef ref;
    std::uint64_t id;
    int dimension;
};

bool physical(::AABBShapeComponent const& shape) {
    return nearHeight(shape.mAABB->max.y - shape.mAABB->min.y, .6f);
}

// Lower the player again right before a travel step. False means this step
// belongs to someone else or to a pose the engine owns.
bool lower(Target const& target, ::AABBShapeComponent const& shape) {
    auto actor = target.ref.tryUnwrap<::Actor>();
    if (!actor || &*actor->mBuiltInComponents->mAABBShapeComponent != &shape ||
        !actor->hasRuntimeID() || actor->getRuntimeID().rawID != target.id ||
        static_cast<int>(actor->getDimensionId()) != target.dimension ||
        !actor->isAlive() || actor->isSwimming() || actor->isGliding() || actor->isSleeping() ||
        actor->getVehicle() || actor->isInWater() || actor->isSpectator()) return false;
    float const w = shape.mBBDim->x;
    float const h = shape.mBBDim->y;
    if (!nearHeight(w, .6f) ||
        !(nearHeight(h, 1.8f) || nearHeight(h, 1.5f) || nearHeight(h, .6f))) return false;
    if (!actor->isCrawling())
        ::SynchedActorDataAccess::setActorFlag(actor->getEntityContext(), ::ActorFlags::Crawling, true);
    if (actor->isCrawling() && !physical(shape)) actor->synchronousSetSize(w, .6f);
    return true;
}
} // namespace
} // namespace parcool::crawl
