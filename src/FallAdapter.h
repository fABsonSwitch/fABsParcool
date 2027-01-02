#pragma once

#include "Breakfall.h"

#include <cstdint>

class ServerPlayer;

namespace parcool::fall {

bool start() noexcept;
bool stop() noexcept;
void reset() noexcept;

// A dedicated server confirms its own landings. It asks for the key state.
void               confirm(std::uint64_t playerId, Breakfall::Landing const& landing) noexcept;
[[nodiscard]] bool permitted() noexcept;

// Submit only the local player selected by the movement simulation.
void                            host(ServerPlayer& player, bool control) noexcept;
[[nodiscard]] Breakfall::Effect local(
    std::uint64_t playerId,
    Input const&  input,
    Motion&       motion,
    bool          held,
    bool          allowBreakfall,
    float         yawDegrees,
    float         playerSpeed,
    int           timingTicks = 0
) noexcept;

} // namespace parcool::fall
