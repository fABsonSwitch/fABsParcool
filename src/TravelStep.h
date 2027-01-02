#pragma once

namespace parcool {
// The integrated host can run travel before or after normalTick sees the
// local input. Only consume a command early from its actual starting point.
struct TravelStep {
    float x{}, y{}, z{}, dx{}, dz{};
    bool consumed{};
    bool launch{};
    float dy{};
    bool path{};

    // Keep holding a fixed ledge across host ticks. Each moving cable
    // point belongs to just one tick, including any early travel.
    static constexpr bool applyGrip(bool cable, bool fresh, bool travelled) noexcept {
        return !cable || (fresh && !travelled);
    }

    // A takeoff belongs to the exact point where the client chose it. A rope
    // or a fixed grip replaces that step.
    static constexpr bool launches(bool leap, bool ledge, bool rope, bool held) noexcept {
        return (leap || ledge) && !rope && !held;
    }

    // A vault is defined by absolute move points. Subtract only a small
    // prediction error. A teleport or a knockback cancels the correction.
    constexpr float pathRise(float here) const noexcept {
        float const error=y-here;
        return path && error>=-.75f && error<=.75f ? dy+error : dy;
    }

    // Keep blocked axes, direction changes and external forces intact.
    // Java takes its first drag sample in air, including on slippery blocks.
    static constexpr float airDrag(float launchSpeed, float after) noexcept {
        if (!(launchSpeed*after>0.f && after*after<=launchSpeed*launchSpeed)) return after;
        return launchSpeed*.91f;
    }

    bool take(float px, float py, float pz) noexcept {
        if (consumed) return false;
        float const a=px-x, b=py-y, c=pz-z;
        if (!(a*a+b*b+c*c <= .000025f)) return false;
        consumed=true;
        return true;
    }
};
} // namespace parcool
