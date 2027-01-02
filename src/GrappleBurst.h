#pragma once
#include "Grapple.h"

namespace parcool::grapple {
struct Burst {
    float count{},speed{},radius{};
};
// Java adds eight block particles at the anchor, each with up to .1 speed per
// axis. Bedrock takes one speed scale and an emitter radius instead.
constexpr Burst catchBurst{8.f,.1f,.05f};

// Grapple.onPhaseChanged. Independent of the action sounds setting.
constexpr bool caught(Phase before,Phase after) noexcept {
    return before!=Phase::Attached && after==Phase::Attached;
}

// Grapple.anchoredState. The anchor sits .09 off the face, so its own cell is
// usually air. Then use the first solid neighbour in Java direction order.
template<class Air>
std::optional<std::array<int,3>> anchoredCell(Point anchor,Air&& air) {
    std::array<int,3> cell{int(std::floor(anchor[0])),int(std::floor(anchor[1])),int(std::floor(anchor[2]))};
    if(!air(cell))return cell;
    constexpr std::array<int,3> sides[]={{0,-1,0},{0,1,0},{0,0,-1},{0,0,1},{-1,0,0},{1,0,0}};
    for(auto const& side:sides) {
        std::array<int,3> next{cell[0]+side[0],cell[1]+side[1],cell[2]+side[2]};
        if(!air(next))return next;
    }
    return {};
}
} // namespace parcool::grapple
