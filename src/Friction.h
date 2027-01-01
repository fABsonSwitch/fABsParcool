#pragma once

namespace parcool {
constexpr bool poweredFrictionTick(bool damageWithoutGlove,bool powered,int tick) noexcept {
    return damageWithoutGlove && powered && tick%4==0;
}

// SlideDown and RideZipline preserve the old hurt timer even when the player
// has just taken another hit. Never restore through a removed entity.
template<class Actor, class Resolve, class Damage>
void applyFriction(Actor& player, Resolve resolve, Damage damage) {
    struct Restore {
        Actor* original;
        int ticks;
        Resolve& lookup;
        ~Restore() {
            if (auto* live = lookup(); live == original) live->mInvulnerableTime = ticks;
        }
    } restore{&player, player.mInvulnerableTime, resolve};
    player.mInvulnerableTime = 0;
    damage();
}
} // namespace parcool
