#include "DodgeAdapter.h"
#include "DodgeEdge.h"
#include "DodgeStrength.h"
#include "Settings.h"

#include "ll/api/event/EventBus.h"
#include "ll/api/event/entity/ActorHurtEvent.h"
#include "ll/api/memory/Hook.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/legacy/ActorRuntimeID.h"
#include "mc/server/ServerPlayer.h"
#include "mc/world/actor/ActorHurtResult.h"
#include "mc/world/actor/HurtParameters.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/Level.h"
#include "mc/world/phys/AABB.h"

#include <algorithm>
#include <cstdint>
#include <mutex>
#include <optional>
#include <utility>
#include <vector>

namespace parcool::dodge {
namespace {
struct Window {
    std::uint64_t  id{};
    int            dimension{};
    std::uintptr_t hostAddress{};
    int            hostTicks{};
    bool           active{};
};
std::mutex guard;
Window window;
DodgeStrength strength;
ll::event::ListenerPtr listener;

Horizontal clip(LocalPlayer& p, float x, float z) {
    auto const& body = p.getAABB();
    auto area = body;
    area.min.x += (std::min)(x, 0.f);
    area.max.x += (std::max)(x, 0.f);
    area.min.z += (std::min)(z, 0.f);
    area.max.z += (std::max)(z, 0.f);
    area.min.y -= .6f;
    area.max.y = body.min.y + .001f;
    std::vector<::AABB> blocks;
    p.getDimensionBlockSource().fetchAABBs(blocks, area, false);
    return limitToEdge(x, z, [&](float dx, float dz) {
        for (auto const& block : blocks) {
            if (block.max.y <= area.min.y || block.max.y > area.max.y) continue;
            if (body.max.x + dx > block.min.x && body.min.x + dx < block.max.x &&
                body.max.z + dz > block.min.z && body.min.z + dz < block.max.z) return true;
        }
        return false;
    });
}

// How much stronger a deadly hit was than the one the engine is working on.
thread_local float deadly = 1.f;

// The window that protects this actor from the source, if there is one.
std::optional<Window> protection(::Actor& actor, ::ActorDamageSource const& source) {
    auto const address = reinterpret_cast<std::uintptr_t>(&actor);
    Window sampled;
    {
        std::lock_guard lock(guard);
        if (!window.active || window.hostAddress != address || window.hostTicks > Dodge::protectedTicks) return {};
        sampled = window;
    }
    auto const cfg = settings::current();
    if (!cfg.enabled || !cfg.dodge || !actor.hasRuntimeID() || actor.getRuntimeID().rawID != sampled.id ||
        static_cast<int>(actor.getDimensionId()) != sampled.dimension || actor.getLevel().isClientSide() ||
        !actor.isAlive() || actor.isSpectator() || !source.isReducedByArmorReduction()) return {};
    return sampled;
}

void hurt(ll::event::ActorHurtEvent& e) noexcept {
    try {
        if (e.isCancelled() || !(e.damage() > 0.f)) return;
        auto& actor = e.self();
        auto const found = protection(actor, e.source());
        if (!found) return;
        auto const& sampled = *found;
        auto const address = sampled.hostAddress;
        // Preserve the engine event and other side effects. Java sets the
        // new damage to zero only for sources that do not bypass armor.
        float const amount = DodgeStrength::original(e.damage(), float(actor.mLastHurt), int(actor.mInvulnerableTime),
                                                     std::exchange(deadly, 1.f));
        e.damage() = 0.f;
        std::lock_guard lock(guard);
        // A reset or a move may have come in since the window was read.
        if (window.id != sampled.id || window.dimension != sampled.dimension || window.hostAddress != address) return;
        strength.block({sampled.id, address, sampled.dimension, int(actor.mTickCount)}, amount,
                       float(actor.mLastHurt), int(actor.mInvulnerableTime));
    } catch (...) {}
}

LL_TYPE_INSTANCE_HOOK(
    DeadlyHit, ll::memory::HookPriority::Normal, ::Player, &::Player::$_hurt, ::ActorHurtResult,
    ::ActorDamageSource const& source, float damage, ::HurtParameters const& how
) {
    float ratio = 1.f;
    try {
        if (damage > 0.f && protection(*this, source)) {
            float const last = mLastHurt;
            int const   timer = mInvulnerableTime;
            float const passed = DodgeStrength::survivable(damage, last, timer, (std::max)(1.f, static_cast<float>(getHealth())));
            if (passed != damage) {
                ratio = damage / passed;
                damage = passed;
            }
        }
    } catch (...) {}
    auto const outer = std::exchange(deadly, ratio);
    auto result = origin(source, damage, how);
    deadly = outer;
    return result;
}
bool deadlyHook{};
} // namespace

bool start() noexcept {
    try {
        if (!deadlyHook) deadlyHook = DeadlyHit::hook() >= 0;
        if (!deadlyHook) return false;
        if (!listener)
            listener = ll::event::EventBus::getInstance().emplaceListener<ll::event::ActorHurtEvent>(
                hurt, ll::event::EventPriority::Low);
        return static_cast<bool>(listener);
    } catch (...) { return false; }
}

bool stop() noexcept {
    reset();
    try {
        if (deadlyHook && DeadlyHit::unhook()) deadlyHook = false;
        if (listener && ll::event::EventBus::getInstance().removeListener(listener)) listener.reset();
        return !listener && !deadlyHook;
    } catch (...) { return false; }
}

void reset() noexcept {
    std::lock_guard lock(guard);
    window = {};
    strength.reset();
}

void local(LocalPlayer& p, Dodge const& action) noexcept {
    try {
        if (unsigned(p.getClientSubId()) != 0 || !p.hasRuntimeID()) return;
        auto const id = static_cast<std::uint64_t>(p.getRuntimeID().rawID);
        auto const dimension = static_cast<int>(p.getDimensionId());
        {
            std::lock_guard lock(guard);
            if (window.id != id || window.dimension != dimension) {
                window = {id, dimension};
                strength.reset();
            }
            if (action.started) window.hostTicks = 0;
            window.active = action.protects(false);
        }
        if (!action.doing || !id || !p.isOnGround()) return;
        auto const result = clip(p, static_cast<float>(action.x), static_cast<float>(action.z));
        auto& delta = *p.mBuiltInComponents->mStateVectorComponent->mPosDelta;
        delta.x = result.x;
        delta.z = result.z;
    } catch (...) { reset(); }
}

void host(ServerPlayer& p, bool control) noexcept {
    try {
        if (!p.hasRuntimeID() || !p.mIsHostingPlayer) return;
        auto const id = static_cast<std::uint64_t>(p.getRuntimeID().rawID);
        auto const dimension = static_cast<int>(p.getDimensionId());
        bool const available = control && p.isAlive() && !p.isSpectator() && !p.getVehicle();
        std::lock_guard lock(guard);
        // Changes only the stored strength. The timer and health stay, and
        // the engine still judges every later hit.
        auto const address = reinterpret_cast<std::uintptr_t>(static_cast<::Actor*>(&p));
        if (auto const value = strength.restore({id, address, dimension, int(p.mTickCount)},
                                                p.isAlive() && !p.isSpectator(), float(p.mLastHurt),
                                                int(p.mInvulnerableTime)))
            p.mLastHurt = *value;
        if (!id || window.id != id || window.dimension != dimension) return;
        window.hostAddress = available ? address : 0;
        if (!available) window.active = false;
        if (window.active && window.hostTicks <= Dodge::protectedTicks) ++window.hostTicks;
    } catch (...) { reset(); }
}

} // namespace parcool::dodge
