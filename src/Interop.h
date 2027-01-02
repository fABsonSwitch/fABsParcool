#pragma once

#include <cstdint>
struct PlaybackApiV1;
#include "../include/EpicParcoolDodge.h"

namespace parcool::interop {

// Publish only the local simulation. Clear when the actor goes away or on disable.
void publish(std::uint64_t actor, bool running, bool fastSwimming, float stamina,
             float maximum, bool exhausted) noexcept;
void reset() noexcept;

// Live speed gates. Call outside game-state locks. Ordinary combat alone is allowed.
void withPlayback(void (*visit)(PlaybackApiV1 const&,void*),void* user);
[[nodiscard]] bool replaying() noexcept;
[[nodiscard]] bool blocked(std::uint64_t actor, bool playbackActive = replaying()) noexcept;
[[nodiscard]] bool epicCombat() noexcept;
[[nodiscard]] bool epicMenuOpen() noexcept;
struct CombatFrame {
    bool battle{}, movementLocked{}, inaction{};
    bool handlesDodge{};
    std::uint32_t generation{};
    int nativeKey{};
};
std::uint32_t dodgeExchange(std::uint32_t operation, EpicParcoolDodgeV1 const* data) noexcept;
[[nodiscard]] CombatFrame combatFrame(std::uint64_t actor, std::int32_t dimension) noexcept;
void combatFlip(std::uint64_t actor, std::int32_t dimension, CombatFrame const& frame, bool backward) noexcept;

} // namespace parcool::interop
