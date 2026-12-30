#pragma once

#include "Dodge.h"
#include "TrickJump.h"
#include "Vault.h"
#include <cstdint>
#include <optional>

class LocalPlayer;
namespace parcool::render {
bool start();
bool stop();
void reset();
// Supply accepted starts, never raw input. oldCharge and charge are normalized.
struct Jumps {
    TrickJump::Type trick{TrickJump::Type::None};
    bool strideMirror{}, longJump{}, charging{}, chargeJump{};
    float oldCharge{}, charge{};
    bool slide{}; // Active state. Latch slideYaw on the first active tick.
    float slideYaw{};
    std::optional<Vault::Type> vault{};      // Start tick only
    std::optional<Dodge::Animation> dodge{}; // Start tick only
    float dodgeYaw{};
    bool wallJump{}, wallMirror{}, wallRun{};
    bool horizontalWall{}, horizontalMirror{};
    float horizontalYaw{}, horizontalDistance{};
    bool diving{}, airDive{}, divedIntoWater{}, sky{};
    bool hiding{}, hideStanding{};
    float hideYaw{};
    float diveInitial{}, divePrevious{}, diveCurrent{}, leanForward{}, leanLeft{};
    bool breakfall{}, roll{}; // Confirmed landing start only
};
void tick(::LocalPlayer& player, bool running, bool fastSwimming, bool enabled = true, Jumps jumps = {});
// Accepted stock skeleton edits for diagnostics. This is not a visibility test.
std::uint64_t submissions() noexcept;
} // namespace parcool::render
