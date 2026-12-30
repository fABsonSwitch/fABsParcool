#pragma once

#include "Obstacle.h"
#include <optional>

class LocalPlayer;

namespace parcool::hook {
// Simulation calls run on the local tick. Only the input latch crosses
// threads, and is armed while the main-hand hook owns a gameplay action.
struct Frame {
    bool enabled{}, canStart{}, jumpPressed{}, sneak{}, inFluid{};
    float forward{}, left{};
};
struct Result {
    std::optional<obstacle::Vector> velocity;
    bool active{}, attached{};
};
bool key(int code,bool pressed) noexcept;
void reset() noexcept;
Result local(LocalPlayer&, Frame const&) noexcept;
} // namespace parcool::hook
