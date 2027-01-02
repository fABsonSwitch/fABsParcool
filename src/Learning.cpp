#include "Learning.h"
#include "Settings.h"

#ifndef PARCOOL_LEARNING_TEST
#include "ll/api/mod/NativeMod.h"
#include "mc/legacy/ActorRuntimeID.h"
#include "mc/server/ServerPlayer.h"
#include "mc/world/actor/player/Player.h"
#include "mc/world/attribute/AttributeInstance.h"
#include "mc/world/attribute/AttributeInstanceConstRef.h"
#endif

#include <cstdint>
#include <mutex>
#include <string>
#include <utility>

namespace parcool::learning {
namespace {
// The server saves these tags with the player in this world. An absent tag
// means the skill has never been learned. Reading progress creates no tags.
auto const tags = [] {
    std::array<std::string, skills.size()> result;
    for (auto const& skill : skills) {
        result[static_cast<std::size_t>(skill.id)] = std::string("fabsparcool.learned.") + skill.key;
    }
    return result;
}();

// True while a dedicated server owns the skill tree.
bool mirrored = false;

bool learningEnabled() noexcept {
    auto const config = settings::current();
    return config.enabled && (config.skillTree || mirrored);
}

struct ActorKey {
    std::uintptr_t world;
    std::uint64_t  actor;

    bool operator==(ActorKey const&) const = default;
};

std::mutex guard;
Progress   snapshot;
ActorKey   owner{};
Skill      pendingSkill = Skill::Run;

std::uint64_t session = 0;

void warn(char const* message) noexcept {
#ifndef PARCOOL_LEARNING_TEST
    try {
        ll::mod::NativeMod::current()->getLogger().warn("{}", message);
    } catch (...) {}
#else
    (void)message;
#endif
}

int level(ServerPlayer& player) {
    auto attr = player.getAttribute(Player::LEVEL());
    if (!attr.mPtr) return -1;
    float const value = attr.mPtr->mCurrentValue;
    // Only integer levels with exact single-level increments are spendable.
    if (!(value >= 0 && value <= 16777216.0f)) return -1;
    auto const result = static_cast<int>(value);
    return static_cast<float>(result) == value ? result : -1;
}

} // namespace

Progress read(ServerPlayer& player, std::uint32_t registered) {
    Progress result;
    result.registered = registered;
    int const xp      = level(player);
    if (xp < 0) return result;
    result.ready = true;
    result.level = xp;
    for (auto const& skill : skills) {
        if (result.available(skill.id) && player.hasTag(tags[static_cast<std::size_t>(skill.id)])) {
            result.unlocked |= bit(skill.id);
        }
    }
    result.runLearned        = (result.unlocked & bit(Skill::Run)) != 0;
    result.swimLearned       = (result.unlocked & bit(Skill::Swim)) != 0;
    result.crawlLearned      = (result.unlocked & bit(Skill::Crawl)) != 0;
    result.chargeJumpLearned = (result.unlocked & bit(Skill::ChargeJump)) != 0;
    return result;
}

// Java ActionCapabilities.unlock spends whole experience levels. Save
// first so a full tag list cannot charge a player for a rejected grant.
void purchase(ServerPlayer& player, Skill skill, int before) {
    auto const& tag  = tags[static_cast<std::size_t>(skill)];
    int const   cost = Progress::cost(skill);
    if (!player.addTag(tag)) {
        warn("ParCool could not save the skill. No levels were spent.");
        return;
    }
    try {
        player.addLevels(-cost);
        if (level(player) == before - cost && player.hasTag(tag)) return;
    } catch (...) {
        // Re-read the host level in case the debit happened before an error.
    }
    int const after = level(player);
    if (after >= 0 && after < before) player.addLevels(before - after);
    if (player.hasTag(tag)) player.removeTag(tag);
    if (level(player) != before || player.hasTag(tag)) {
        warn("ParCool could not fully roll back a skill purchase. Check the player's XP and skill tags.");
    } else {
        warn("ParCool rolled back a failed skill purchase.");
    }
}
bool start(std::filesystem::path const&) noexcept {
    // Unlocks belong in world player data, never in the global mod config.
    std::lock_guard lock(guard);
    snapshot = {};
    owner    = {};
    ++session;
    return true;
}

bool registerSkill(Skill skill) noexcept {
    std::lock_guard lock(guard);
    auto const*     entry = info(skill);
    if (!entry || (entry->parent != Skill::None && !snapshot.available(entry->parent))) return false;
    snapshot.registered |= bit(skill);
    return true;
}

void reset() noexcept {
    std::lock_guard lock(guard);
    auto const      registered = snapshot.registered;
    snapshot                   = {};
    snapshot.registered        = registered;
    owner                      = {};
    mirrored                   = false;
    ++session;
}

bool enabled() noexcept {
    std::lock_guard lock(guard);
    return learningEnabled();
}

Progress progress() noexcept {
    std::lock_guard lock(guard);
    return snapshot;
}

void mirror(Progress const& remote) noexcept {
    std::lock_guard lock(guard);
    auto const registered = snapshot.registered;
    bool const waiting    = snapshot.pending;
    mirrored              = true;
    snapshot              = remote;
    snapshot.registered &= registered;
    snapshot.pending = waiting;
}

Skill takeRequest() noexcept {
    std::lock_guard lock(guard);
    if (!mirrored || !snapshot.pending) return Skill::None;
    snapshot.pending = false;
    return std::exchange(pendingSkill, Skill::None);
}

bool request(bool swim) noexcept { return request(swim ? Skill::Swim : Skill::Run); }

bool request(Skill skill) noexcept {
    std::lock_guard lock(guard);
    if (!learningEnabled() || !snapshot.canLearn(skill)) return false;
    pendingSkill     = skill;
    snapshot.pending = true;
    return true;
}

void tick(ServerPlayer& player) noexcept {
    try {
        if (player.isClientSide() || !player.isAlive()) {
            reset();
            return;
        }
        ActorKey const   key{reinterpret_cast<std::uintptr_t>(&player.getLevel()), player.getRuntimeID().rawID};
        std::unique_lock lock(guard);
        auto const       epoch      = session;
        auto const       registered = snapshot.registered;
        lock.unlock();
        auto now = read(player, registered);
        lock.lock();
        if (epoch != session || registered != snapshot.registered) return;
        // Recheck the selection, XP, tree setting and tags at dispatch.
        // Leave pending set while game callbacks run outside the UI mutex.
        if (snapshot.pending && owner == key && now.canLearn(pendingSkill) && learningEnabled()) {
            auto const skill = pendingSkill;
            lock.unlock();
            purchase(player, skill, now.level);
            now = read(player, registered);
            lock.lock();
            if (epoch != session) return;
            now.registered = snapshot.registered;
        }
        owner    = key;
        snapshot = now;
    } catch (...) {
        reset();
        warn("ParCool could not access the host player's skill data.");
    }
}
} // namespace parcool::learning
