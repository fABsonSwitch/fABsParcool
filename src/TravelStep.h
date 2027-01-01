#pragma once

namespace parcool {
// The integrated host can run travel before or after normalTick sees the
// local input. Only consume a command early from its actual starting point.
struct TravelStep {
    float x{}, y{}, z{}, dx{}, dz{};
    bool consumed{};
    bool launch{};
    float dy{};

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
