#pragma once

namespace parcool {
// The integrated host can run travel before or after normalTick sees the
// local input. Only consume a command early from its actual starting point.
struct TravelStep {
    float x{}, y{}, z{}, dx{}, dz{};
    bool consumed{};

    bool take(float px, float py, float pz) noexcept {
        if (consumed) return false;
        float const a=px-x, b=py-y, c=pz-z;
        if (!(a*a+b*b+c*c <= .000025f)) return false;
        consumed=true;
        return true;
    }
};
} // namespace parcool
