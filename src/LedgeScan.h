#pragma once

#include "Wall.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <span>

namespace parcool {

// HangOn in ParCool 4.0.2.0 uses standing bounds even when the current
// pose is different. The adapter supplies world coordinates at the feet.
struct LedgeScan {
    using Box       = obstacle::Box;
    using Vector    = obstacle::Vector;
    using Direction = Wall::Direction;

    struct HangState {
        Direction direction{};
        Box       handBoundingBox{};
        double    yCollisionDistance{};
        bool      fullWall{};
        Vector    grabbingPoint{}; // material lookup, 0.1 below the contact
    };
    struct AnimationData {
        float rightToWall{}, leftToWall{}, backToWall{}, movementLeft{};
    };

    static constexpr Vector getGrabbingPoint(Box const& body, Direction d, double y) noexcept {
        auto axis = [&](int i, int sign) {
            return (body.min[i] + body.max[i]) * .5 + sign * (body.max[i] - body.min[i]) * .75;
        };
        return {axis(0, d.x), y, axis(2, d.z)};
    }

    static constexpr Box getGrabbingHandAABB(Box const& body, Direction d) noexcept {
        double const height = body.max[1] - body.min[1];
        Box          hand   = body;
        hand.min[1]         = body.max[1] + height * .125;
        hand.max[1]         = body.max[1] + height * .25;
        auto const point    = getGrabbingPoint(body, d, 0.);
        // Java AABB sorts its endpoints, including negative wall normals.
        for (int i : {0, 2}) {
            if (!(i == 0 ? d.x : d.z)) continue;
            double const center = (body.min[i] + body.max[i]) * .5;
            hand.min[i]         = std::min(point[i], center);
            hand.max[i]         = std::max(point[i], center);
        }
        return hand;
    }

    // Query returns a span or container of world-space collision boxes.
    // Friction receives a continuous world point and returns a float or an
    // empty optional for unloaded blocks. No callback data escapes the scan.
    template <class Query, class Friction>
    static std::optional<HangState> scan(Box const& body, Direction d, Query&& query, Friction&& friction) {
        if (!body.valid() || !d || d.x < -1 || d.x > 1 || d.z < -1 || d.z > 1) return {};
        double const height = body.max[1] - body.min[1];
        auto const   reach =
            body.sweptBounds({d.x * .25 * (body.max[0] - body.min[0]), 0., d.z * .25 * (body.max[2] - body.min[2])});
        auto const hand = getGrabbingHandAABB(body, d);
        if (!hand.valid()) return {};
        Box bounds                    = reach;
        bounds.max[1]                 = hand.max[1];
        auto&&               result   = query(bounds);
        std::span<Box const> shapes   = result;
        auto                 occupied = [&](Box const& b) {
            constexpr double e = 1.e-7;
            for (auto const& s : shapes) {
                if (b.min[0] < s.max[0] - e && b.max[0] > s.min[0] + e && b.min[1] < s.max[1] - e
                    && b.max[1] > s.min[1] + e && b.min[2] < s.max[2] - e && b.max[2] > s.min[2] + e)
                    return true;
            }
            return false;
        };
        if (!occupied(reach) || occupied(hand)) return {};
        double const down = -height * .2;
        double const dy   = obstacle::sweep(hand, {0., down, 0.}, shapes)[1];
        if (!(dy > down)) return {};
        auto const                 point    = getGrabbingPoint(body, d, hand.min[1] + dy - .1);
        std::optional<float> const material = friction(point);
        if (!material || !std::isfinite(*material) || *material > .9) return {};
        Box lower    = reach;
        lower.max[1] = lower.min[1] + height / 3.;
        return HangState{d, hand, dy, occupied(lower), point};
    }

    // A prediction replay can advance gravity once between grip samples.
    // Recheck the original surface at the new horizontal position. Never
    // extend the reach of a first grab or accept a stale grip. Turning a corner
    // keeps one side of the wall, so it may coincide with that step.
    template<class Query, class Friction>
    static std::optional<HangState> follow(Box body, Direction d, HangState const& previous,
                                           Query&& query, Friction&& friction) {
        if (!d || d.x * previous.direction.x + d.z * previous.direction.z <= 0) return {};
        double const top = previous.handBoundingBox.min[1] + previous.yCollisionDistance;
        double const gap = top - getGrabbingHandAABB(body,d).min[1];
        if (!(gap > 0. && gap <= .079)) return {};
        body.min[1] += gap + .001;
        body.max[1] += gap + .001;
        auto hit = scan(body,d,query,friction);
        if (!hit || std::abs(hit->handBoundingBox.min[1]+hit->yCollisionDistance-top) > 1.e-6)
            return {};
        hit->handBoundingBox.min[1] -= gap + .001;
        hit->handBoundingBox.max[1] -= gap + .001;
        hit->yCollisionDistance = gap;
        return hit;
    }

    // HangOn.AnimationData.get uses position difference, not velocity.
    static AnimationData
    animation(HangState const& state, float yaw, Vector displacement, float previousLeft) noexcept {
        if (!state.direction) return {};
        auto const normal = state.direction.asVec();
        // Vec3.yRot(PI/2f) uses the Mth sine table, including the small
        // cosine at the half-turn sample in exact side comparisons.
        constexpr double cosine     = 1.2246467991473532e-16f;
        auto             tangentDot = [&](Vector const& v) {
            return (normal[0] * cosine + normal[2]) * v[0] + (normal[2] * cosine - normal[0]) * v[2];
        };
        double const  along = tangentDot(displacement);
        AnimationData data{};
        data.movementLeft =
            std::abs(along) < 1.e-5 ? previousLeft : std::clamp(previousLeft + (along > 0 ? .2f : -.2f), 0.f, 1.f);
        if (!state.fullWall) return data;
        auto const  look = Wall::aimFromYaw(yaw);
        float const back = -float(normal[0] * look[0] + normal[2] * look[2]);
        float const side = std::clamp(back / .7071f, 0.f, 1.f);
        if (tangentDot(look) <= 0.) data.rightToWall = side;
        if (tangentDot(look) >= 0.) data.leftToWall = side;
        data.backToWall = std::clamp((back - .7071f) / (1.f - .7071f), 0.f, 1.f);
        return data;
    }
};
} // namespace parcool
