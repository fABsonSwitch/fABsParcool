#pragma once

#include "HangDown.h"
#include "PoleClimb.h"

class LocalPlayer;

namespace parcool::bar {

// Run only on the local player's simulation thread.
std::optional<HangDown::Bar> scan(LocalPlayer& player) noexcept;
PoleClimb::Block             query(LocalPlayer& player, int x, int y, int z) noexcept;

} // namespace parcool::bar
