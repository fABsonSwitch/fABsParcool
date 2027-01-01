#pragma once

#include "Crawl.h"

#include <cmath>
#include <numbers>
#include <optional>

namespace parcool {

// Action 16 is requested once by Crawl.onStartInLocalClient. The parent
// may continue after Super Sprint ends and after the slide runs out.
class Slide {
public:
    static constexpr int duration = 20;

    bool   doing     = false;
    bool   started   = false;
    bool   finished  = false;
    int    doingTick = 0;
    double x         = 0;
    double z         = 0;

    constexpr void reset() noexcept { *this = Slide{}; }

    struct Step { double x,z; };
    [[nodiscard]] std::optional<Step> nextStep() const noexcept {
        if(!doing || doingTick+1>=duration) return {};
        return sample(doingTick+1);
    }

    // EntityUtil.getHorizontalMaximumSpeed uses a fixed 0.6 friction and
    // float arithmetic before Slide scales the result as a double.
    [[nodiscard]] static constexpr double startSpeed(float playerSpeed) noexcept {
        constexpr float friction     = 0.6f;
        float const     acceleration = playerSpeed * (0.216f / (friction * friction * friction));
        float const     maximum      = acceleration / (1.f - 0.91f * friction);
        return 1.25 * maximum;
    }

    void step(
        Input const&  input,
        Motion const& motion,
        Crawl const&  crawl,
        float         yawDegrees,
        float         playerSpeed,
        bool          allowSlide = true
    ) noexcept {
        step(input, motion, crawl.doing, crawl.requestSlide, yawDegrees, playerSpeed, allowSlide);
    }

    // Call after Crawl. While doing, use x/z for self movement and retain
    // current vertical velocity and collision handling. Stop overriding on
    // finish so vanilla movement resumes from the player's current state.
    void step(
        Input const&  input,
        Motion const& motion,
        bool          crawling,
        bool          requestSlide,
        float         yawDegrees,
        float         playerSpeed,
        bool          allowSlide = true
    ) noexcept {
        bool const wasDoing = doing;
        // Parent.finish() recursively stops its children before their tick.
        bool const activeAtTick = wasDoing && crawling;
        bool const ready        = delay.tick(activeAtTick);
        doingTick               = activeAtTick ? doingTick + 1 : 0;

        bool const permitted = input.enabled && allowSlide && crawling && !motion.exhausted && !input.spectator
                            && !input.flying && !input.fallFlying && !input.inFluid;
        started  = permitted && ready && requestSlide && std::isfinite(yawDegrees) && std::isfinite(playerSpeed)
                && playerSpeed >= 0;
        doing    = started || (permitted && activeAtTick && doingTick < duration);
        finished = wasDoing && !doing;
        if (!doing) {
            x = z = 0;
            return;
        }
        if (started) {
            double const radians = yawDegrees * (std::numbers::pi / 180.0);
            double const speed   = startSpeed(playerSpeed);
            initialX             = -std::sin(radians) * speed;
            initialZ             = std::cos(radians) * speed;
        }
        // The active samples are 0..19. The 0.7 endpoint at 20 is never
        // applied because the continuation test runs first.
        auto const v=sample(doingTick);
        x=v.x;
        z=v.z;
    }

private:
    Step sample(int tick) const noexcept {
        double const scale = 1.0 + (static_cast<double>(tick) / duration) * (0.7 - 1.0);
        return {initialX * scale,initialZ * scale};
    }
    StartDelay delay;
    double     initialX = 0;
    double     initialZ = 0;
};

} // namespace parcool
