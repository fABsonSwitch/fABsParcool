#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>

namespace parcool {
// Dodge zeroes a hit, so the engine forgets its strength and an equal hit
// inside the same hurt timer counts as stronger. Keep the real strength until
// the next host tick, after the engine has written its own. Inside a running
// timer the engine passes only the extra damage and adds it to the last strength.
class DodgeStrength {
public:
    struct Target {
        std::uint64_t  id{};
        std::uintptr_t address{};
        int            dimension{};
        int            tick{};
    };
    static constexpr int lifetime  = 2;
    static constexpr int fullTimer = 10; // An accepted hit restarts the hurt timer here.

    void reset() noexcept { *this = {}; }

    // The engine takes the health first and offers the hit for blocking after
    // that, which is too late for a deadly one. Returns the damage to pass on
    // instead: it still counts as a new hit, but leaves the player alive until
    // the block gives the health back. Twice the damage allows for difficulty.
    [[nodiscard]] static float survivable(float damage, float last, int timer, float health) noexcept {
        float const before = timer > 0 ? last : 0.f;
        if (!(damage > before) || !(health > 0.f) || !((damage - before) * 2.f >= health)) return damage;
        return before + health * .25f;
    }

    // What the event would have offered for the full hit. Armour has already
    // reduced both, so scale the total by how much smaller the passed hit was.
    [[nodiscard]] static float original(float offered, float last, int timer, float ratio) noexcept {
        float const before = timer > 0 ? last : 0.f;
        return (before + offered) * ratio - before;
    }

    // Call once the hit is zeroed. Last and timer are the values before it.
    void block(Target const& hit, float amount, float last, int timer) noexcept {
        if (!hit.id || !hit.address || !(amount > 0.f) || !std::isfinite(amount)) return;
        float const before = timer > 0 ? last : 0.f;
        float       total  = before + amount;
        if (timer > 0 && owns(hit) && fresh(hit.tick)) total = (std::max)(total, strength);
        strength = total;
        written  = before;
        target   = hit;
    }

    // Returns the strength to store, at most once. Any other last strength is
    // a later real hit and stays. A timer that did not restart means that the
    // blocked hit was cancelled.
    [[nodiscard]] std::optional<float> restore(Target const& now, bool alive, float last, int timer) noexcept {
        if (!(strength > 0.f) || now.id != target.id) return std::nullopt;
        bool const valid = alive && owns(now) && fresh(now.tick)
            && timer >= fullTimer - lifetime && last == written;
        float const value = strength;
        reset();
        if (!valid) return std::nullopt;
        return value;
    }

private:
    [[nodiscard]] bool owns(Target const& other) const noexcept {
        return strength > 0.f && target.id == other.id && target.address == other.address
            && target.dimension == other.dimension;
    }
    [[nodiscard]] bool fresh(int tick) const noexcept {
        return static_cast<std::uint32_t>(tick) - static_cast<std::uint32_t>(target.tick)
            <= static_cast<std::uint32_t>(lifetime);
    }

    Target target{};
    float  strength{};
    float  written{}; // What the engine stores for the zeroed hit.
};
} // namespace parcool
