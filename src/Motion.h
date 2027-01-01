#pragma once
#include "ActionCosts.h"

namespace parcool {

// ContinuableAction.tick increments the idle timer before isReadyToStart.
// A finish leaves it at zero, making the third subsequent tick eligible.
struct StartDelay {
    int            idleTicks = 0;
    constexpr bool tick(bool doing) noexcept {
        if (doing) idleTicks = 0;
        else if (idleTicks < 3) ++idleTicks;
        return idleTicks >= 3;
    }
};

// One local-player simulation tick. The adapter resolves settings, learning
// and event permissions in allowRun/allowSwim before stepping the core.
struct Input {
    bool enabled    = true;
    bool allowRun   = true;
    bool allowSwim  = true;
    bool fastMove   = false; // FAST_MOVE is held
    bool forward    = false; // hasForwardImpulse()
    bool sprinting  = false;
    bool slowed     = false; // isMovingSlowly()
    bool onGround   = false;
    bool inFluid    = false;
    bool standing   = true;
    bool swimming   = false; // isSwimming()
    bool swimPose   = false; // Pose.SWIMMING
    bool flying     = false;
    bool fallFlying = false;
    bool spectator  = false;
    bool infinite   = false; // creative or inexhaustible
    bool runBlocked = false; // Crawl, HangOn, HangDown, Dive or Dodge active
    bool useStamina = true;  // Bedrock setting, independent of creative mode
};

// ParCool 4.0.2.0 defaults. Keep one instance per player and simulation side.
class Motion {
public:
    static constexpr int maxStamina = 2000;
    int staminaLimit = maxStamina;
    bool boots{};
    constexpr void equipment(bool chestGloves,bool traceurBoots) noexcept {
        boots=traceurBoots;
        staminaLimit=maxStamina+(int(chestGloves)+int(boots))*(maxStamina/5);
        if(stamina>staminaLimit)stamina=staminaLimit;
    }

    bool running   = false;
    bool swimming  = false;
    int  stamina   = maxStamina;
    bool exhausted = false;

    constexpr void reset() noexcept { *this = Motion{}; }

    // Absolute amount for one transient ADD_VALUE movement modifier.
    [[nodiscard]] constexpr float speedBonus() const noexcept {
        return (running ? 0.02f : swimming ? 0.04f : 0.0f)*(boots?1.15f:1.f);
    }

    // Apply only a nonzero action cost. An unpaid remainder causes
    // exhaustion after the action, matching ParCoolStamina.consume.
    constexpr void consume(Input const& input, int cost) noexcept {
        if (cost <= 0 || !input.useStamina || input.infinite || input.spectator || exhausted) return;
        stamina -= cost;
        if (stamina <= 0) {
            stamina   = 0;
            exhausted = true;
        }
        recoveryDelay = 30;
    }

    constexpr void beginTick(Input const& input) noexcept {
        // ActionProcessor runs local stamina recovery before action gates.
        bool const infinite = input.infinite || input.spectator;
        if (input.useStamina) {
            recover(input.onGround, infinite);
        } else {
            stamina       = staminaLimit;
            exhausted     = false;
            recoveryDelay = 0;
        }
    }

    constexpr void stepLocomotion(Input const& input) noexcept {
        bool const eligible = input.enabled && !input.spectator && !input.flying && !input.fallFlying && !exhausted
                           && input.fastMove && !input.slowed;

        // canContinue adds a forward-impulse check. A failed continuation
        // finishes the action without attempting to restart it this tick.
        bool const runReady  = runDelay.tick(running);
        bool const swimReady = swimDelay.tick(swimming);
        running = eligible && input.allowRun && !input.runBlocked && !input.inFluid && input.standing && input.sprinting
               && (running ? input.forward : runReady);
        swimming = eligible && input.allowSwim && input.inFluid && input.swimPose && input.swimming
                && (swimming ? input.forward : swimReady);

        // Both actions cost 0 on start/finish and 2 on each working tick,
        // including the first. Exhaustion blocks the next eligibility check.
        if (running || swimming) consume(input, running ? costs::fast_run.working : costs::fast_swim.working);
    }

    constexpr void step(Input const& input) noexcept {
        beginTick(input);
        stepLocomotion(input);
    }

private:
    int                  recoveryDelay = 0;
    StartDelay           runDelay;
    StartDelay           swimDelay;

    constexpr void recover(bool onGround, bool infinite) noexcept {
        if (recoveryDelay > 0) --recoveryDelay;
        if (!infinite && recoveryDelay > 0) return;

        if (infinite) exhausted = false;
        stamina += infinite ? 50 : onGround ? 10 : 4;
        // ParCoolStamina.recover clears exhaustion only on overshoot.
        if (stamina > staminaLimit) {
            stamina   = staminaLimit;
            exhausted = false;
        }
    }
};

} // namespace parcool
