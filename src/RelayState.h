#pragma once

#include "Learning.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>

// Plain data shared by the client and the dedicated server. Keep the layout
// and the version in step. Both sides refuse any other version.
namespace parcool::relay {
inline constexpr std::uint32_t protocol = 1;

enum Flag : std::uint32_t {
    Control      = 1u << 0,  // Actions are allowed, no menu or vehicle
    Moving       = 1u << 1,  // An action supplies this step
    Dodging      = 1u << 2,
    CrawlPose    = 1u << 3,
    ClearFall    = 1u << 4,
    RollHeld     = 1u << 5,
    TapHeld      = 1u << 6,
    CanBreakfall = 1u << 7,
    Zipline      = 1u << 8,
    Powered      = 1u << 9,
    Descending   = 1u << 10,
    Sky          = 1u << 11,
    CloseGlider  = 1u << 12,
    Swimming     = 1u << 13,
    Rope         = 1u << 14,
    All          = (1u << 15) - 1,
};

struct Action {
    std::uint32_t sequence{};
    std::uint32_t flags{};
    std::uint32_t epoch{}; // A new value asks for progress and cables again.
    float         bonus{};
    float         descentStart{};
    constexpr bool has(Flag f) const noexcept { return (flags & f) != 0; }
};

// The largest speed bonuses ParCool grants for Fast Run and Fast Swim.
inline constexpr float runBonus = .0231f, swimBonus = .0461f; // With Traceur boots

// What a server lets a player do. Skills decide, never the client's word.
struct Rules {
    bool          enabled{true};
    bool          skillTree{true};
    std::uint32_t allowed{~0u};
    bool          damageWithoutGlove{true};
    constexpr bool permits(learning::Progress const& p, learning::Skill s) const noexcept {
        return enabled && (allowed & learning::bit(s)) && (!skillTree || p.learned(s));
    }
};

inline std::optional<Action> accept(Action a, std::uint32_t last, Rules const& rules,
                                    learning::Progress const& p) noexcept {
    using learning::Skill;
    // Wrapping compare. A replayed or reordered message changes nothing.
    if (std::int32_t(a.sequence - last) <= 0 || (a.flags & ~std::uint32_t(All))) return {};
    if (!std::isfinite(a.bonus) || !std::isfinite(a.descentStart) || a.bonus < 0) return {};
    auto drop = [&](Flag f) { a.flags &= ~std::uint32_t(f); };
    if (!rules.enabled || !a.has(Control)) {
        a.flags = 0;
        a.bonus = 0;
        return a;
    }
    bool const swim = a.has(Swimming);
    a.bonus = rules.permits(p, swim ? Skill::Swim : Skill::Run) ? std::min(a.bonus, swim ? swimBonus : runBonus) : 0;
    if (!rules.permits(p, Skill::Dodge)) drop(Dodging);
    if (!rules.permits(p, Skill::Breakfall)) { drop(CanBreakfall); drop(RollHeld); drop(TapHeld); }
    if (!rules.permits(p, Skill::Crawl)) drop(CrawlPose);
    if (!rules.permits(p, Skill::SlideDown)) drop(Descending);
    if (!rules.permits(p, Skill::Skydive)) drop(Sky);
    a.descentStart = std::clamp(a.descentStart, -512.f, 512.f);
    return a;
}

// How far a client may differ from the server's own simulation. Farthest
// legal ParCool step is a fast grapple release. Nothing extends a teleport.
inline constexpr float stepLimit = 4.f;
// Keep accepting for the round trip after an action ends.
inline constexpr int graceTicks = 20;

struct Lease {
    int  ticks{};
    bool tick() noexcept { return ticks > 0 && --ticks >= 0; }
    void renew(bool moving) noexcept { if (moving) ticks = graceTicks; }
};

// One message per tick is normal. Allow short bursts after a stall.
struct Budget {
    int  left{40};
    void tick() noexcept { left = std::min(left + 2, 40); }
    bool take() noexcept { return left > 0 && left-- > 0; }
};
} // namespace parcool::relay
