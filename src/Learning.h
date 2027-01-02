#pragma once

#include <array>
#include <cstdint>
#include <filesystem>

class ServerPlayer;

namespace parcool::learning {

enum class Skill {
    Run,
    Swim,
    Crawl,
    ChargeJump,
    Vault,
    Breakfall,
    TrickJump,
    LongJump,
    Dodge,
    Dive,
    Skydive,
    HorizontalWallRun,
    WallJump,
    WallRun,
    Castaway,
    Slide,
    HideInBlock,
    HangOn,
    ClimbUp,
    PoleClimb,
    SlideDown,
    HangDown,
    None
};

struct SkillInfo {
    Skill       id;
    char const* key;
    char const* name;
    int         cost;
    Skill       parent;
};

// ParCool 4.0.2.0 skilltree/{runs,crawl,hang}.json, English names and
// registered learning costs. Keep the original four public IDs stable.
// The catalogue describes Java. Only registered skills are purchasable.
inline constexpr std::array<SkillInfo, static_cast<std::size_t>(Skill::None)> skills{
    {
     {Skill::Run, "fast_run", "Fast Run", 1, Skill::None},
     {Skill::Swim, "fast_swim", "Fast Swim", 2, Skill::Run},
     {Skill::Crawl, "crawl", "Crawl", 1, Skill::None},
     {Skill::ChargeJump, "charge_jump", "Charge Jump", 3, Skill::Crawl},
     {Skill::Vault, "vault", "Vault", 3, Skill::Run},
     {Skill::Breakfall, "breakfall", "Breakfall", 4, Skill::Vault},
     {Skill::TrickJump, "trick_jump", "Trick Jump", 2, Skill::Run},
     {Skill::LongJump, "long_jump", "Long Jump", 3, Skill::TrickJump},
     {Skill::Dodge, "dodge", "Dodge", 6, Skill::TrickJump},
     {Skill::Dive, "dive", "Dive", 2, Skill::Run},
     {Skill::Skydive, "skydive", "Skydive", 3, Skill::Dive},
     {Skill::HorizontalWallRun, "horizontal_wall_run", "H Wall Run", 5, Skill::Run},
     {Skill::WallJump, "wall_jump", "Wall Jump", 3, Skill::Run},
     {Skill::WallRun, "wall_run", "Wall Run", 3, Skill::WallJump},
     {Skill::Castaway, "castaway", "Castaway", 3, Skill::WallRun},
     {Skill::Slide, "slide", "Slide", 5, Skill::Crawl},
     {Skill::HideInBlock, "hide_in_block", "Hide In Block", 4, Skill::Crawl},
     {Skill::HangOn, "hang_on", "Hang On", 1, Skill::None},
     {Skill::ClimbUp, "climb_up", "Climb Up", 5, Skill::HangOn},
     {Skill::PoleClimb, "pole_climb", "Pole Climb", 3, Skill::ClimbUp},
     {Skill::SlideDown, "slide_down", "Slide Down", 3, Skill::HangOn},
     {Skill::HangDown, "hang_down", "Hang Down", 4, Skill::HangOn},
     }
};
static_assert(skills.size() <= 32);
static_assert([] {
    for (std::size_t i = 0; i < skills.size(); ++i) {
        auto const& entry = skills[i];
        if (static_cast<std::size_t>(entry.id) != i || entry.cost <= 0) return false;
        if (entry.parent != Skill::None && static_cast<std::size_t>(entry.parent) >= i) return false;
    }
    return true;
}());

[[nodiscard]] constexpr SkillInfo const* info(Skill skill) noexcept {
    auto const i = static_cast<std::size_t>(skill);
    return i < skills.size() ? &skills[i] : nullptr;
}

[[nodiscard]] constexpr std::uint32_t bit(Skill skill) noexcept {
    return info(skill) ? (1u << static_cast<unsigned>(skill)) : 0u;
}

struct Progress {
    static constexpr int runCost        = info(Skill::Run)->cost;
    static constexpr int swimCost       = info(Skill::Swim)->cost;
    static constexpr int crawlCost      = info(Skill::Crawl)->cost;
    static constexpr int chargeJumpCost = info(Skill::ChargeJump)->cost;

    bool          ready             = false;
    bool          runLearned        = false;
    bool          swimLearned       = false;
    int           level             = 0;
    bool          pending           = false;
    bool          crawlLearned      = false;
    bool          chargeJumpLearned = false;
    std::uint32_t registered        = bit(Skill::Run) | bit(Skill::Swim) | bit(Skill::Crawl) | bit(Skill::ChargeJump);
    std::uint32_t unlocked          = 0;

    [[nodiscard]] static constexpr int cost(Skill skill) noexcept {
        auto const* entry = info(skill);
        return entry ? entry->cost : 0;
    }

    [[nodiscard]] constexpr bool available(Skill skill) const noexcept { return (registered & bit(skill)) != 0; }

    [[nodiscard]] constexpr bool learned(Skill skill) const noexcept {
        if (!available(skill)) return false;
        switch (skill) {
        case Skill::Run:
            return runLearned;
        case Skill::Swim:
            return swimLearned;
        case Skill::Crawl:
            return crawlLearned;
        case Skill::ChargeJump:
            return chargeJumpLearned;
        default:
            return (unlocked & bit(skill)) != 0;
        }
    }

    [[nodiscard]] constexpr bool canLearn(Skill skill) const noexcept {
        auto const* entry = info(skill);
        return ready && !pending && entry && available(skill) && !learned(skill) && level >= entry->cost
            && (entry->parent == Skill::None || learned(entry->parent));
    }

    [[nodiscard]] constexpr bool canLearn(bool swim) const noexcept {
        return canLearn(swim ? Skill::Swim : Skill::Run);
    }
};

bool start(std::filesystem::path const& configDir) noexcept;
// Register additional gameplay handlers in tree order after start().
bool registerSkill(Skill skill) noexcept;
void reset() noexcept;

// UI threads only read snapshots and enqueue a single purchase.
[[nodiscard]] Progress progress() noexcept;
bool                   request(bool swim) noexcept;
bool                   request(Skill skill) noexcept;

// A dedicated server owns progress there. Mirror its answer for the menu and
// hand a requested purchase to the connection instead of a local host.
void  mirror(Progress const& remote) noexcept;
Skill takeRequest() noexcept;
// Whether skills are bought, by the settings or by the server.
[[nodiscard]] bool enabled() noexcept;

// Saved tags and XP of one player, on the thread that owns the world.
[[nodiscard]] Progress read(ServerPlayer& player, std::uint32_t registered);
void                   purchase(ServerPlayer& player, Skill skill, int before);

// Called for the selected local host on the server simulation thread.
void tick(ServerPlayer& player) noexcept;

} // namespace parcool::learning
