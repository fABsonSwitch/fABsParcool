#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>

namespace parcool {
// Dodge zeroes a hit, so the engine stores zero as that hit's strength and
// an equal hit inside the same hurt timer counts as stronger. Keep the real
// strength until the next host tick, after the engine has written its own.
class DodgeStrength {
public:
    struct Target {
        std::uint64_t  id{};
        std::uintptr_t address{};
        int            dimension{};
        int            tick{};
    };
    static constexpr int lifetime = 2;

    void reset() noexcept { *this = {}; }

    // Call once the hit is zeroed. Last and timer are the values before it.
    void block(Target const& hit, float amount, float last, int timer) noexcept {
        if (!hit.id || !hit.address || !(amount > 0.f) || !std::isfinite(amount)) return;
        bool const sameBurst = owns(hit) && fresh(hit.tick) && last == 0.f;
        // A running timer without a blocked hit belongs to an earlier hit.
        if (timer > 0 && !sameBurst) return;
        strength = timer > 0 ? (std::max)(strength, amount) : amount;
        target   = hit;
    }

    // Returns the strength to store, at most once. A nonzero last strength
    // is a real hit and always stays.
    [[nodiscard]] std::optional<float> restore(Target const& now, bool alive, float last, int timer) noexcept {
        if (!(strength > 0.f) || now.id != target.id) return std::nullopt;
        bool const valid = alive && owns(now) && fresh(now.tick) && timer > 0 && last == 0.f;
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
};
} // namespace parcool
