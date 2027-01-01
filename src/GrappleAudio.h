#pragma once
#include "Grapple.h"

namespace parcool::grapple {
struct Cue {
    char const* event{};
    float volume{},pitch{};
};

// Grapple.onStart, onPhaseChanged and onStop. A miss first retracts
// silently, then plays cancel when the line has returned to the hand.
inline Cue transition(Phase before,Phase after,bool enabled) noexcept {
    if(!enabled || before==after)return {};
    if(after==Phase::Flying)return {"parcool.grapple.shot",.7f,1.5f};
    if(after==Phase::Attached)return {"parcool.grapple.attach",.9f,1.4f};
    if(after!=Phase::Idle)return {};
    if(before==Phase::Attached)return {"parcool.grapple.detach",.4f,1.6f};
    return {"parcool.grapple.cancel",.4f,1.3f};
}

struct Wind {
    float volume{},pitch{.7f};
};
// GrappleSwingSoundInstance uses the full three-dimensional rope velocity,
// unlike the camera's horizontal speed or the final collision displacement.
inline Wind wind(Phase phase,Point velocity,bool enabled) noexcept {
    if(!enabled || phase!=Phase::Attached)return {};
    auto gain=length(velocity)/1.4;
    if(!std::isfinite(gain))return {};
    return {float(std::clamp(gain,0.,1.))*.7f,float(std::clamp(.7+.5*gain,.7,1.5))};
}
} // namespace parcool::grapple
