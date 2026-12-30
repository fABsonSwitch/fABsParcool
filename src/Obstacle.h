#pragma once

#include <array>
#include <cmath>
#include <numbers>
#include <span>

class Player;

namespace parcool::obstacle {

using Vector = std::array<double, 3>; // X, Y, Z
struct Box {
    Vector min;
    Vector max;

    bool valid() const noexcept {
        for (int i = 0; i < 3; ++i)
            if (!std::isfinite(min[i]) || !std::isfinite(max[i]) || min[i] >= max[i]) return false;
        return true;
    }

    constexpr Box inset(double amount) const noexcept {
        Box result = *this;
        for (int i = 0; i < 3; ++i) {
            result.min[i] += amount;
            result.max[i] -= amount;
        }
        return result;
    }

    constexpr Box sweptBounds(Vector delta) const noexcept {
        Box result = *this;
        for (int i = 0; i < 3; ++i) {
            if (delta[i] < 0) result.min[i] += delta[i];
            else result.max[i] += delta[i];
        }
        return result;
    }
};

inline Vector horizontal(double yawDegrees, double length) noexcept {
    double const yaw = yawDegrees * (std::numbers::pi / 180.0);
    return {-std::sin(yaw) * length, 0., std::cos(yaw) * length};
}

// Clip the displacement one axis at a time, in Java block-collision order.
// No auto-step, jumping or entity push. A face touching on an orthogonal
// axis must allow sliding parallel to it.
constexpr Vector sweep(Box body, Vector delta, std::span<Box const> shapes) noexcept {
    constexpr double epsilon = 1.e-7;
    auto magnitude = [](double d) { return d < 0 ? -d : d; };
    bool const zFirst = magnitude(delta[0]) < magnitude(delta[2]);
    for (int axis : {1, zFirst ? 2 : 0, zFirst ? 0 : 2}) {
        double& move = delta[axis];
        if (move == 0.) continue;
        int const a = (axis + 1) % 3;
        int const b = (axis + 2) % 3;
        for (auto const& wall : shapes) {
            if (body.max[a] <= wall.min[a] + epsilon || body.min[a] >= wall.max[a] - epsilon ||
                body.max[b] <= wall.min[b] + epsilon || body.min[b] >= wall.max[b] - epsilon) continue;
            if (move > 0.) {
                double const gap = wall.min[axis] - body.max[axis];
                if (gap >= -epsilon && gap < move) move = gap > 0. ? gap : 0.;
            } else {
                double const gap = wall.max[axis] - body.min[axis];
                if (gap <= epsilon && gap > move) move = gap < 0. ? gap : 0.;
            }
            if (move == 0.) break;
        }
        body.min[axis] += move;
        body.max[axis] += move;
    }
    return delta;
}

// Call on the player's simulation thread for a candidate sprint trick.
bool trickClear(Player& player) noexcept;
bool diveClear(Player& player, bool inAir) noexcept;

} // namespace parcool::obstacle
