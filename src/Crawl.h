#pragma once

#include "Motion.h"

namespace parcool {

// Forced poses belong to another system. Input::swimPose is the observed pose.
enum class ForcedPose { none, swimming, other };

struct CrawlInput {
    bool       active            = false; // CRAWL held with DOWN_KEY
    bool       canCrouch         = true;  // clearance for the crouching pose
    bool       otherSwimMark     = false; // exclude Crawl's own mark
    bool       dive              = false;
    bool       horizontalWallRun = false;
    bool       hangOn            = false;
    bool       dodge             = false;
    bool       hideInBlock       = false;
    ForcedPose forcedPose        = ForcedPose::none;
};

// Action 15, after Hide In Block. While doing, enforce the low pose and
// suppress local sprint. Fast Run sees the previous tick's doing state.
struct Crawl {
    bool doing        = false;
    bool started      = false;
    bool finished     = false;
    bool requestSlide = false;
    int  notDoingTick = 0;

    constexpr void reset() noexcept { *this = Crawl{}; }

    constexpr void step(
        Input const&      input,
        Motion const&     motion,
        CrawlInput const& crawl,
        bool              superSprint = false,
        bool              allowCrawl  = true
    ) noexcept {
        // ContinuableAction.tick runs before start/finish. Its readiness
        // check requires three idle ticks, including the prospective start.
        bool const wasDoing = doing;
        notDoingTick = wasDoing ? 0 : static_cast<int>(static_cast<unsigned>(notDoingTick) + 1u);

        bool const permitted = input.enabled && allowCrawl && !input.spectator && !input.flying
                            && !input.fallFlying && !input.inFluid && !motion.exhausted
                            && !crawl.dive && !crawl.horizontalWallRun && !crawl.hangOn
                            && !crawl.dodge && !crawl.hideInBlock;
        if (wasDoing) {
            doing = permitted && (crawl.active || crawl.forcedPose == ForcedPose::swimming
                               || crawl.otherSwimMark || (!crawl.canCrouch && input.swimPose));
        } else {
            doing = permitted && notDoingTick >= 3 && crawl.forcedPose == ForcedPose::none
                 && (crawl.active || input.swimPose);
        }
        started      = doing && !wasDoing;
        finished     = !doing && wasDoing;
        requestSlide = started && superSprint; // Slide checks its own eligibility.
    }
};

} // namespace parcool
