#pragma once

#include "PoseRig.h"
#include "../include/ParcoolApi.h"
#include <cstdint>

namespace parcool::pose {
// Prepare a complete result in private storage before modifying caller memory.
inline bool payload(Sample const& sample, float const* rest, float* live, std::uint32_t count) noexcept {
    if (!rest || !live || rest==live || count!=PARCOOL_BODY_FLOATS) return false;
    rig::Channels base{},input{},out{};
    static_assert(rig::written==8 && std::tuple_size_v<rig::Raw> == 6);
    for (unsigned i=0;i<count;++i) {
        if (!(std::abs(rest[i])<=1024.f && std::abs(live[i])<=65536.f)) return false;
        base[i/6][i%6]=rest[i];
        input[i/6][i%6]=live[i];
    }
    if (!rig::solve(sample,base,input,out)) return false;
    for (unsigned i=0;i<count;++i) live[i]=out[i/6][i%6];
    return true;
}
} // namespace parcool::pose
