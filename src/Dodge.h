#pragma once

#include "Motion.h"
#include "../include/EpicParcoolDodge.h"

#include <cmath>
#include <numbers>

namespace parcool {

struct DodgeDirection {
    float forward{}, left{};

    // Dodge.canStart samples discrete logical keys, including cancellation.
    // Only fall back to Bedrock's movement vector for analogue-only input.
    static constexpr DodgeDirection sample(bool up, bool down, bool l, bool r,
                                           float moveForward, float moveLeft) noexcept {
        if (up || down || l || r)
            return {float(int(up) - int(down)), float(int(l) - int(r))};
        return {moveForward, moveLeft};
    }
};

// ParCool 4.0.2.0, action 23. Sample the same key as Breakfall but trigger
// only on its rising edge. Direction and speed are latched at the start.
class Dodge {
public:
    struct Combat {
        uint64_t actor;
        int dimension;
        uint32_t generation;
        int key, nativeKey;
        float forwardImpulse, leftImpulse;
        EpicParcoolDodgeFnV1 exchange;
    };
    enum class Animation { Back, Right, Left, Front };
    static constexpr int duration = 12;
    static constexpr int protectedTicks = 7;
    static constexpr int startCost = costs::dodge.start;

    bool      doing      = false;
    bool      started    = false;
    bool      finished   = false;
    int       doingTick  = 0;
    double    x          = 0;
    double    z          = 0;
    float     startedYaw = 0;
    Animation animation  = Animation::Front;

    void reset() noexcept {
        cancel();
        *this = Dodge{};
    }

    [[nodiscard]] constexpr bool protects(bool bypassesArmor) const noexcept {
        return doing && doingTick < protectedTicks && !bypassesArmor;
    }

    // EntityUtil.getHorizontalMaximumSpeed(player), in blocks per tick.
    [[nodiscard]] static constexpr float startSpeed(float playerSpeed) noexcept {
        constexpr float friction = .6f;
        float const acceleration = playerSpeed * (.216f / (friction * friction * friction));
        return acceleration / (1.f - .91f * friction);
    }

    void step(Input const& input, Motion& motion, bool held, float forward, float left,
              float yawDegrees, float playerSpeed, bool allowDodge = true, bool epicCombat = false,
              Combat const* combat = nullptr) noexcept {
        bool const pressed = held && !wasHeld;
        wasHeld = held;
        bool const ready = delay.tick(doing);
        doingTick = doing ? doingTick + 1 : 0;
        bool const allowed = input.enabled && allowDodge && input.standing && input.onGround
                          && !input.spectator && !input.flying && !input.fallFlying && !input.inFluid
                          && !motion.exhausted;
        started = finished = false;
        if (doing) {
            if (allowed && epicCombat==inBattle && doingTick < duration) return;
            finished = true;
            doing = false;
            x = z = 0;
            return;
        }
        if (pending.sequence) {
            if (!allowed || !epicCombat || !combat || !combat->exchange || pending.actor!=combat->actor ||
                pending.dimension!=combat->dimension || pending.generation!=combat->generation ||
                pending.key!=combat->key || pending.nativeKey!=combat->nativeKey || ++waitTicks>4) {
                cancel();
                return;
            }
            auto result = send(EPC_POLL, &pending);
            if (result==EPC_PENDING) return;
            pending={};
            send=nullptr;
            if (result==EPC_ACCEPTED) {
                x=offeredX; z=offeredZ;
                inBattle=started=doing=true;
            }
            return;
        }
        if (epicCombat && (!combat || !combat->exchange || !combat->key)) return;
        if (!ready || !allowed || !pressed || !std::isfinite(forward) || !std::isfinite(left)
            || !std::isfinite(yawDegrees) || !std::isfinite(playerSpeed) || playerSpeed < 0) return;
        int const f = (forward > 0) - (forward < 0);
        int const r = (left < 0) - (left > 0);
        if (!f && !r) return;

        animation = f > 0 ? Animation::Front : f < 0 ? Animation::Back
                  : r > 0 ? Animation::Right : Animation::Left;
        double const turn = std::atan2(-static_cast<double>(r), static_cast<double>(f));
        double const angle = turn * (180. / std::numbers::pi);
        startedYaw = yawDegrees;
        if (f && r) startedYaw -= static_cast<float>(std::abs(angle) < 90. ? angle : 180. + angle);
        // Vec3.yRot applies the local angle with the opposite sign to yaw.
        double const yaw = yawDegrees * (std::numbers::pi / 180.) - static_cast<float>(turn);
        float const speed = startSpeed(playerSpeed);
        if (!std::isfinite(speed)) return;
        auto const dx = -std::sin(yaw) * speed, dz = std::cos(yaw) * speed;
        if (epicCombat) {
            // Preserve the initial movement until the integrated host has
            // arbitrated native skills. Only it can spend Epic Fight stamina.
            EpicParcoolDodgeV1 q{sizeof(q),1,combat->actor,++sequence,combat->dimension,combat->generation,
                                 combat->key,combat->nativeKey,combat->forwardImpulse,combat->leftImpulse};
            if (combat->exchange(EPC_OFFER,&q)==EPC_PENDING) {
                pending=q; waitTicks=0; send=combat->exchange;
                offeredX=dx; offeredZ=dz;
            }
            return;
        }
        inBattle=false;
        x = dx;
        z = dz;
        started = doing = true;
        motion.consume(input, startCost);
    }

private:
    // Only the ParCool-side resolver is retained, never a foreign DLL address.
    inline static uint64_t sequence{};
    EpicParcoolDodgeFnV1 send{};
    EpicParcoolDodgeV1 pending{};
    int waitTicks{};
    bool inBattle{};
    double offeredX{}, offeredZ{};
    void cancel() noexcept {
        if (pending.sequence && send) send(EPC_CANCEL,&pending);
        pending={};
        send=nullptr;
    }
    StartDelay delay;
    bool       wasHeld = false;
};
} // namespace parcool
