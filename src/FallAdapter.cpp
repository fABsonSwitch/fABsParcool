#include "FallAdapter.h"
#include "Learning.h"
#include "Settings.h"

#include "ll/api/memory/Hook.h"
#include "mc/deps/shared_types/v1_26_20/block/MaterialType.h"
#include "mc/legacy/ActorRuntimeID.h"
#include "mc/deps/shared_types/legacy/actor/ArmorSlot.h"
#include "mc/world/item/ItemStack.h"
#include "mc/server/ServerPlayer.h"
#include "mc/world/actor/ActorDamageSource.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/Level.h"

#include <mutex>

namespace parcool::fall {
namespace {
struct Session {
    std::uint64_t      owner{};
    std::uintptr_t     hostAddress{};
    int                dimension{};
    bool               permitted{};
    int                timingTicks{};
    Breakfall          action;
    Breakfall::Landing pending;
};

std::mutex guard;
Session    session;
bool       installed{};

float landingMultiplier(Player& player, float distance, float multiplier) noexcept {
    try {
        // Matching a runtime ID alone would also catch the predicting client.
        auto const address = reinterpret_cast<std::uintptr_t>(&player);
        {
            std::lock_guard lock(guard);
            if (!session.permitted || session.hostAddress != address) return multiplier;
        }
        // Settings can change after the last sampled local input.
        auto const config = settings::current();
        if (!config.enabled || !config.breakfall
            || (config.skillTree && !learning::progress().learned(learning::Skill::Breakfall)))
            return multiplier;
        if (!player.hasRuntimeID() || player.getLevel().isClientSide() || !player.isAlive() || player.isSpectator()
            || player.isFlying() || player.isGliding() || player.isSleeping() || player.isCrawling()
            || player.isSwimming() || player.getVehicle() || player.isInWater()
            || ::Actor::isInLiquid(
                ::SharedTypes::v1_26_20::MaterialType::Lava,
                player.getDimensionBlockSource(),
                player.getAABB(),
                {}
            ))
            return multiplier;

        auto const      id        = player.getRuntimeID().rawID;
        auto const      dimension = static_cast<int>(player.getDimensionId());
        std::lock_guard lock(guard);
        if (!session.permitted || session.hostAddress != address || session.owner != id
            || session.dimension != dimension || session.pending.mode != Breakfall::Mode::None)
            return multiplier;
        auto const& feet=player.getArmor(SharedTypes::Legacy::ArmorSlot::Feet);
        bool const boots=!feet.isNull() && feet.getTypeName()=="parcool:traceur_boots";
        auto const result = session.action.land(true, distance, multiplier, session.timingTicks,
                                                Breakfall::reductionFor(boots));
        if (result.mode == Breakfall::Mode::None) return multiplier;
        session.pending = result;
        // Bedrock still executes its own landing and damage pipeline.
        return result.cancelled ? 0.f : result.multiplier;
    } catch (...) {
        return multiplier;
    }
}

LL_TYPE_INSTANCE_HOOK(
    FallHook,
    ll::memory::HookPriority::Normal,
    Player,
    &Player::$causeFallDamageToActor,
    float,
    float               distance,
    float               multiplier,
    ::ActorDamageSource source
) {
    if (source.mCause == ::SharedTypes::Legacy::ActorDamageCause::Fall && distance > 0 && multiplier > 0)
        multiplier = landingMultiplier(*this, distance, multiplier);
    return origin(distance, multiplier, source);
}
} // namespace

bool start() noexcept {
    if (installed) return true;
    reset();
    try {
        installed = FallHook::hook() >= 0;
    } catch (...) {
        return false;
    }
    return installed;
}

bool stop() noexcept {
    reset();
    try {
        if (installed && FallHook::unhook()) installed = false;
    } catch (...) {
        return false;
    }
    return !installed;
}

void reset() noexcept {
    std::lock_guard lock(guard);
    session = {};
}

void confirm(std::uint64_t playerId, Breakfall::Landing const& landing) noexcept {
    std::lock_guard lock(guard);
    if (playerId && session.owner == playerId && session.permitted) session.pending = landing;
}

bool permitted() noexcept {
    std::lock_guard lock(guard);
    return session.permitted;
}

void host(ServerPlayer& player, bool control) noexcept {
    try {
        if (!player.hasRuntimeID() || !player.mIsHostingPlayer) return;
        auto const      id        = player.getRuntimeID().rawID;
        auto const      dimension = static_cast<int>(player.getDimensionId());
        std::lock_guard lock(guard);
        if (!id || session.owner != id) return;
        session.dimension   = dimension;
        session.hostAddress = control ? reinterpret_cast<std::uintptr_t>(static_cast<Player*>(&player)) : 0;
        session.action.serverTick();
    } catch (...) {
        reset();
    }
}

Breakfall::Effect local(
    std::uint64_t playerId,
    Input const&  input,
    Motion&       motion,
    bool          held,
    bool          allowBreakfall,
    float         yawDegrees,
    float         playerSpeed,
    int           timingTicks
) noexcept {
    std::lock_guard lock(guard);
    if (session.owner != playerId || !playerId) {
        session       = {};
        session.owner = playerId;
    }
    if (!playerId) return {};
    auto const confirmed = session.pending;
    session.pending      = {};
    auto const effect    = session.action.localTick(confirmed, input, motion, yawDegrees, playerSpeed);
    session.action.sample(held && input.enabled, input.forward);
    session.permitted   = held && Breakfall::eligible(input, motion, allowBreakfall);
    session.timingTicks = timingTicks;
    return allowBreakfall ? effect : Breakfall::Effect{};
}
} // namespace parcool::fall
