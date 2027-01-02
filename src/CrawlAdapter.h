#pragma once

#include "Motion.h"

class LocalPlayer;
class ServerPlayer;
class Player;

namespace parcool::crawl {

struct MovementStats {
    unsigned seen{}, lowBefore{}, lowAtMove{}, lowAfter{};
};
bool start() noexcept;
bool stop() noexcept;
MovementStats movementStats(bool server) noexcept;

// The caller serializes these functions with the movement simulation.
// Reset only when the simulation ends or the player's identity changes.
void reset() noexcept;
bool doing() noexcept;
// The pose this side is asking for. A dedicated server applies it too.
bool held() noexcept;
// Both sides last reported an actual low collision box while crawling.
bool confirmed() noexcept;
bool requestSlide() noexcept;
// Another action supplies this side's whole horizontal step. Drop walking
// acceleration on that side only, until its next tick says otherwise.
void ownStep(Player& player, bool server, bool active, bool launch=false, bool queue=true, bool path=false) noexcept;
bool finishHostStep() noexcept;
bool pending() noexcept;

// Use the previous doing() for Fast Run, then step after Super Sprint.
// Keep ticking with disabled input during unload until pending() is false.
void local(LocalPlayer&, Input const&, Motion const&, bool held, bool superSprint, bool allowCrawl,
           bool forcedLow=false, bool remote=false) noexcept;
void host(ServerPlayer&, bool allowed) noexcept;

// Shared movement hook, independent of the crawl pose.
void setSkydive(bool active) noexcept;

} // namespace parcool::crawl
