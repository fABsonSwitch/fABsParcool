#pragma once

#include "Dodge.h"
#include "GrappleAdapter.h"
#include "HangDown.h"
#include "PoleClimb.h"
#include "SlideDown.h"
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
    bool hanging{}, fullWall{}, climbing{}, climbJump{}, castaway{};
    float ledgeYaw{}; // Facing into the ledge. Jump and castaway are start events.
    float ledgeLook{}, ledgeDx{}, ledgeDz{}; // Populated by the render adapter.
    float dy{}, movementSpeed{}, tickTime{};
    HangDown::Axis barAxis{};
    bool barJump{};
    float oldAngle{}, angle{}, oldAngularSpeed{}, angularSpeed{};
    Wall::Direction pole{}, slideDown{};
    hook::Swing grapple{};
    bool riding{};
    obstacle::Vector cableAxis{};
    float rideAngle{};

    void traverse(HangDown const& bar, PoleClimb const& climb, SlideDown const& descent) noexcept {
        barAxis=bar.doing ? bar.axis : HangDown::Axis::None;
        barJump=bar.finished && bar.jumpOff;
        oldAngle=bar.rotation(0);
        angle=bar.rotation(1);
        oldAngularSpeed=bar.speedAt(0);
        angularSpeed=bar.speedAt(1);
        pole=climb.doing ? climb.direction : Wall::Direction{};
        slideDown=descent.doing ? descent.direction : Wall::Direction{};
    }
};
void tick(::LocalPlayer& player, bool running, bool fastSwimming, bool enabled = true, Jumps jumps = {});
// Accepted stock skeleton edits for diagnostics. This is not a visibility test.
std::uint64_t submissions() noexcept;
} // namespace parcool::render
