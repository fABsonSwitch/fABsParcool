#pragma once
#include <array>

#include "Obstacle.h"
#include <optional>

class LocalPlayer;
class MinecraftUIRenderContext;

namespace parcool::hook {
// Simulation calls run on the local tick. Only the input latch crosses
// threads, and is armed while the main-hand hook owns a gameplay action.
struct Frame {
    bool enabled{}, canStart{}, jumpPressed{}, sneak{}, inFluid{};
    float forward{}, left{};
    bool showTarget{true};
    bool actionSounds{true};
};
struct Swing {
    bool active{},attached{};
    obstacle::Vector direction{},acceleration{};
};
struct Result {
    std::optional<obstacle::Vector> velocity;
    bool active{}, attached{};
    Swing pose{};
};
bool key(int code,bool pressed) noexcept;
void replayTick(LocalPlayer&) noexcept;
bool startRenderer() noexcept;
bool stopRenderer() noexcept;
bool stopAudio() noexcept;
void diveAudio(LocalPlayer*,bool,std::array<double,3> const&) noexcept;
void ziplineAudio(LocalPlayer*,float volume) noexcept;
void drawTarget(MinecraftUIRenderContext&,float width,float height) noexcept;
void reset() noexcept;
Result local(LocalPlayer&, Frame const&) noexcept;
} // namespace parcool::hook
