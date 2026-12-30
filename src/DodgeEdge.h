#pragma once

#include <cmath>

namespace parcool::dodge {

// Bedrock counterpart of noDescendingFromEdgeMarks. Keep the ordinary
// collision solver in charge of walls, steps, and vertical motion.
struct Horizontal {
    float x{}, z{};
};

template<class Supported>
Horizontal limitToEdge(float x, float z, Supported supported) {
    if (!std::isfinite(x) || !std::isfinite(z)) return {};
    auto reduce = [](float v) { return v > .05f ? v - .05f : v < -.05f ? v + .05f : 0.f; };
    // Bound the work for extreme speed modifiers or a missing floor.
    int budget = 96;
    while (x && !supported(x, 0.f)) {
        if (!budget--) return {};
        x = reduce(x);
    }
    while (z && !supported(0.f, z)) {
        if (!budget--) return {};
        z = reduce(z);
    }
    while (x && z && !supported(x, z)) {
        if (!budget--) return {};
        x = reduce(x);
        z = reduce(z);
    }
    return {x, z};
}

} // namespace parcool::dodge
