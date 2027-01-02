#include "CrawlAdapter.h"
#include "Crawl.h"
#include "CrawlPose.h"

#include "ll/api/service/Bedrock.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/deps/shared_types/v1_26_20/block/MaterialType.h"
#include "mc/deps/vanilla_components/AABBShapeComponent.h"
#include "mc/entity/components/PlayerInputRequestComponent.h"
#include "mc/legacy/ActorRuntimeID.h"
#include "mc/server/ServerPlayer.h"
#include "mc/world/actor/provider/SynchedActorDataAccess.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/phys/AABB.h"
#ifndef PARCOOL_CRAWL_TEST
#include "Dive.h"
#include "TravelStep.h"
#include <mutex>
#include <optional>
#include "HideAdapter.h"
#include "mc/deps/vanilla_components/StateVectorComponent.h"
#include "ll/api/memory/Hook.h"
#include "mc/deps/ecs/WeakEntityRef.h"
#include "mc/entity/systems/DefaultMoveSystems.h"
#include "mc/entity/components/MobTravelComponent.h"
#endif

#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

namespace parcool::crawl {
namespace {
struct State {
    std::uint64_t owner{};
    Crawl         action{};
    bool          held{};
    Pose          client{};
    Pose          server{};
} state;

#ifndef PARCOOL_CRAWL_TEST
struct Travel {
    std::atomic<::AABBShapeComponent const*> shape{};
    std::atomic<std::shared_ptr<Target const>> target{};
    std::atomic_bool launching{};
    std::atomic_uint seen{}, lowBefore{}, lowAtMove{}, lowAfter{};

    void clear() noexcept {
        launching=false;
        shape.store(nullptr);
        target.store(nullptr);
    }
    void watch(Player& p, bool held) {
        if (!held) {
            if (shape.load()) clear();
            return;
        }
        auto const* current = &*p.mBuiltInComponents->mAABBShapeComponent;
        if (current == shape.load()) return;
        target.store(std::make_shared<Target const>(Target{
            p.getEntityContext().getWeakRef(), static_cast<std::uint64_t>(p.getRuntimeID().rawID),
            static_cast<int>(p.getDimensionId())}));
        shape.store(current);
    }
};
Travel clientTravel, hostTravel;
Travel integratedPlayer;
// Travel callbacks execute on the owning simulation thread. Never retain
// a player reference across frames or rewrite speed through a collision.
struct AirCarry {
    ::AABBShapeComponent const* shape{};
    TravelStep step{};
    void apply(::AABBShapeComponent const& box, ::StateVectorComponent& motion) noexcept {
        if (shape!=&box) return;
        shape=nullptr;
        auto const& pos=*motion.mPos;
        auto& v=*motion.mPosDelta;
        if (!(v.y>0.f && std::abs((box.mAABB->min.y-step.y)-step.dy)<.005f)) return;
        if (std::abs((pos.x-step.x)-step.dx)<.005f) v.x=TravelStep::airDrag(step.dx,v.x);
        if (std::abs((pos.z-step.z)-step.dz)<.005f) v.z=TravelStep::airDrag(step.dz,v.z);
    }
};
thread_local AirCarry localCarry,serverCarry;
std::atomic_bool skydive{};
Travel clientStep, hostStep;
std::mutex pendingLock;
std::optional<TravelStep> pendingStep;
std::atomic_bool queued{};
bool installed{};

// An integrated server tick may process zero, one or multiple movement
// requests. Scale velocity once per actual travel step on the host.
void skyStep(::AABBShapeComponent const& shape, ::StateVectorComponent& motion) noexcept {
    try {
        auto snapshot=integratedPlayer.target.load();
        if (!snapshot) return;
        auto actor=snapshot->ref.tryUnwrap<::Actor>();
        if (!actor || !actor->hasRuntimeID() || actor->getRuntimeID().rawID!=snapshot->id ||
            &*actor->mBuiltInComponents->mAABBShapeComponent!=&shape ||
            static_cast<int>(actor->getDimensionId())!=snapshot->dimension ||
            !actor->isAlive() || actor->isOnGround() || actor->isGliding() || actor->getVehicle() ||
            actor->isInWater() || actor->isUnderLiquid(SharedTypes::v1_26_20::MaterialType::Lava)) return;
        auto& y=motion.mPosDelta->y;
        if (y<0) y=Dive::vertical(y);
    } catch (...) {}
}

// The address only finds a candidate. Confirm the player behind it before
// changing a travel step, in case storage was reused after leaving a world.
bool owns(Travel& travel, ::AABBShapeComponent const& shape) noexcept {
    if (travel.shape.load() != &shape) return false;
    try {
        auto const snapshot = travel.target.load();
        if (!snapshot) return false;
        auto actor = snapshot->ref.tryUnwrap<::Actor>();
        return actor && &*actor->mBuiltInComponents->mAABBShapeComponent == &shape &&
               actor->hasRuntimeID() && actor->getRuntimeID().rawID == snapshot->id &&
               static_cast<int>(actor->getDimensionId()) == snapshot->dimension && actor->isAlive() &&
               !actor->isInWater() && !actor->isGliding() && !actor->getVehicle() && !actor->isSpectator();
    } catch (...) { return false; }
}

bool prepare(Travel& travel, ::AABBShapeComponent const& shape) noexcept {
    try {
        auto const snapshot = travel.target.load();
        bool const low = physical(shape);
        if (!snapshot || travel.shape.load() != &shape || !lower(*snapshot, shape)) return false;
        ++travel.seen;
        if (low) ++travel.lowBefore;
        if (physical(shape)) ++travel.lowAtMove;
        return true;
    } catch (...) { return false; }
}

LL_STATIC_HOOK(
    TravelHook, ll::memory::HookPriority::Normal, &::DefaultMoveSystems::doDefaultMoveSystems, void,
    ::StrictEntityContext const& context,
    ::Optional<::OnGroundFlagComponent const> ground,
    ::Optional<::CanStandOnPowderSnowComponent const> snow,
    ::Optional<::CanStandOnPowderSnowFromEquipmentComponent const> equipment,
    ::Optional<::MoveInputComponent const> input,
    ::AABBShapeComponent const& shape,
    ::ActorRotationComponent const& rotation,
    ::ActorDataFlagComponent const& flags,
    ::FallDistanceComponent& fall,
    ::MobTravelComponent& travel,
    ::StateVectorComponent& motion,
    ::IConstBlockSource const& region
) {
    Travel* sample = clientTravel.shape.load() == &shape ? &clientTravel
                   : hostTravel.shape.load() == &shape ? &hostTravel : nullptr;
    bool const watched = sample && prepare(*sample, shape);
    if (skydive.load() && integratedPlayer.shape.load()==&shape) skyStep(shape,motion);
    localCarry.apply(shape,motion);
    serverCarry.apply(shape,motion);
    // Slide, Dodge and Long Jump supply the entire horizontal velocity. Bedrock's
    // native crawl can add forward acceleration a second time, with
    // different sprint flags on the client and the integrated host. Only
    // suppress that input for this travel step. Leave collision, gravity,
    // friction and the player's held keys to the engine.
    bool const localStep = owns(clientStep, shape);
    bool owned = localStep || owns(hostStep, shape);
    bool airborne = owned && (localStep ? clientStep : hostStep).launching.exchange(false);
    if (queued.load() && owns(integratedPlayer,shape)) {
        auto const& pos = *motion.mPos;
        std::lock_guard lock(pendingLock);
        if (pendingStep && pendingStep->take(pos.x,shape.mAABB->min.y,pos.z)) {
            motion.mPosDelta->x=pendingStep->dx;
            motion.mPosDelta->z=pendingStep->dz;
            if (pendingStep->launch || pendingStep->path) {
                motion.mPosDelta->y=pendingStep->dy;
                airborne=pendingStep->launch;
            }
            owned=true;
        }
    }
    if (owned) {
        auto& local=*travel.mLocalMovementVelocity;
        struct Restore {
            ::Vec3& value;
            float x,z;
            ~Restore() { value.x=x; value.z=z; }
        } restore{local,local.x,local.z};
        local.x=local.z=0.f;
        // Bedrock integrates and damps the velocity after this system returns.
        // Carry one sample through the next call, after contact is resolved.
        if (airborne) {
            auto& carry=localStep ? localCarry : serverCarry;
            auto const& v=*motion.mPosDelta;
            auto const& pos=*motion.mPos;
            carry.step={pos.x,shape.mAABB->min.y,pos.z,v.x,v.z,false,true,v.y};
            carry.shape=&shape;
        }
        origin(context, ground, snow, equipment, input, shape, rotation, flags, fall, travel, motion, region);
    } else {
        origin(context, ground, snow, equipment, input, shape, rotation, flags, fall, travel, motion, region);
    }
    if(cover::anchored(shape,motion))*motion.mPosDelta=Vec3{};
    if (watched && physical(shape)) ++sample->lowAfter;
}
#endif

} // namespace

void reset() noexcept {
#ifndef PARCOOL_CRAWL_TEST
    finishHostStep();
    clientStep.clear();
    hostStep.clear();
    skydive.store(false);
    integratedPlayer.clear();
    clientTravel.clear();
    hostTravel.clear();
#endif
    state = {};
}
#ifndef PARCOOL_CRAWL_TEST
void setSkydive(bool active) noexcept { skydive.store(active); }
bool finishHostStep() noexcept {
    if (!queued.exchange(false)) return false;
    std::lock_guard lock(pendingLock);
    bool const used=pendingStep && pendingStep->consumed;
    pendingStep.reset();
    return used;
}
void ownStep(Player& p, bool server, bool active, bool launch, bool queue, bool path) noexcept {
    auto& step=server ? hostStep : clientStep;
    if (!server) finishHostStep();
    try {
        step.watch(p, active && p.isAlive() && !p.isFlying() && !p.isGliding() && !p.isInWater() &&
                      !p.isSpectator() && !p.getVehicle());
        step.launching=active && launch;
        if (!server && active && queue && step.shape.load()) {
            auto const pos=p.getFeetPos();
            auto const& v=p.getPosDelta();
            std::lock_guard lock(pendingLock);
            pendingStep=TravelStep{pos.x,pos.y,pos.z,v.x,v.z,false,launch,v.y,path};
            queued=true;
        }
    } catch (...) { step.clear(); }
}
bool start() noexcept {
    try {
        if (!installed) installed = TravelHook::hook() >= 0;
        return installed;
    } catch (...) { return false; }
}
bool stop() noexcept {
    finishHostStep();
    clientStep.clear();
    hostStep.clear();
    skydive.store(false);
    integratedPlayer.clear();
    clientTravel.clear();
    hostTravel.clear();
    try {
        if (installed && TravelHook::unhook()) installed = false;
        return !installed;
    } catch (...) { return false; }
}
MovementStats movementStats(bool server) noexcept {
    auto& t = server ? hostTravel : clientTravel;
    return {t.seen.load(), t.lowBefore.load(), t.lowAtMove.load(), t.lowAfter.load()};
}
#endif
bool doing() noexcept { return state.action.doing; }
bool held() noexcept { return state.held; }
bool confirmed() noexcept { return doing() && state.client.physical && state.server.physical; }
bool requestSlide() noexcept { return state.action.requestSlide; }
bool pending() noexcept { return state.client.pending() || state.server.pending(); }

void local(LocalPlayer& p, Input const& input, Motion const& motion,
           bool held, bool superSprint, bool allowCrawl, bool forcedLow, bool remote) noexcept {
    try {
        if (unsigned(p.getClientSubId()) != 0 || !p.hasRuntimeID()) return;
        auto const id = static_cast<std::uint64_t>(p.getRuntimeID().rawID);
        if (!id || !(remote || ll::service::getServerInstance())) {
            reset();
            return;
        }
        if (state.owner != id) {
            reset();
            state.owner = id;
        }
        Input sample = input;
        sample.swimPose = p.isCrawling();
        CrawlInput keys{.active = held};
        if (sample.swimPose && doing() && !held) keys.canCrouch = clearance(p).crouch;
        if (sample.enabled && allowCrawl && (held || sample.swimPose || doing()))
            sample.enabled = eligible(p);
        state.action.step(sample, motion, keys, superSprint, allowCrawl);
        // Never start forcing a pose just because vanilla was already low.
        state.held = (held && doing()) || (forcedLow && sample.enabled && eligible(p));
        apply(p, state.held, state.client);
#ifndef PARCOOL_CRAWL_TEST
        clientTravel.watch(p, state.held && state.client.pending());
#endif
    } catch (...) {
#ifndef PARCOOL_CRAWL_TEST
        clientTravel.clear();
#endif
        state.held = false;
        state.action.reset();
    }
}

void host(ServerPlayer& p, bool allowed) noexcept {
    try {
        if (!state.owner || !p.hasRuntimeID() || !p.mIsHostingPlayer ||
            static_cast<std::uint64_t>(p.getRuntimeID().rawID) != state.owner) return;
        bool const requested = allowed && state.held && eligible(p);
        apply(p, requested, state.server);
#ifndef PARCOOL_CRAWL_TEST
        hostTravel.watch(p, requested && state.server.pending());
        integratedPlayer.watch(p, allowed && !p.isFlying());
#endif
    } catch (...) {
#ifndef PARCOOL_CRAWL_TEST
        hostTravel.clear();
        integratedPlayer.clear();
#endif
        state.held = false;
    }
}
} // namespace parcool::crawl
