#pragma once

#include "Pose.h"

#include <span>
#include <string_view>

namespace parcool::pose::rig {
enum Joint : unsigned { Root, Waist, Torso, Skull, ArmR, ArmL, LegR, LegL, ItemR, ItemL, Size };
constexpr unsigned written = ItemR;
constexpr std::array<std::string_view, Size> names{
    "root","waist","body","head","rightarm","leftarm","rightleg","leftleg","rightitem","leftitem"};
constexpr std::array<int, Size> parents{-1,Root,Waist,Torso,Torso,Torso,Root,Root,ArmR,ArmL};
using Raw = std::array<float, 6>;
using Channels = std::array<Raw, written>;
using Layout = std::array<int, Size>;
struct Node {
    std::string_view name;
    int parent, hierarchy;
    Raw rest;
    Vec scale;
};

inline bool same(std::string_view name, std::string_view wanted) noexcept {
    if (name.size() != wanted.size()) return false;
    for (std::size_t i = 0; i < name.size(); ++i) {
        char c = name[i];
        if (c >= 'A' && c <= 'Z') c = char(c + ('a'-'A'));
        if (c != wanted[i]) return false;
    }
    return true;
}

// Keep a long weapon within the cover while the hidden body is drawn.
// Avoid a singular matrix and preserve any smaller third-party scale.
struct CoverSocket {
    float saved[3]{};
    bool changed[3]{};
    template<class V> void tuck(V& scale) noexcept {
        auto mask=[&](float& v,unsigned axis){
            if(!std::isfinite(v) || std::abs(v)<=.0001f)return;
            saved[axis]=v;
            changed[axis]=true;
            v=std::copysign(.0001f,v);
        };
        mask(scale.x,0);mask(scale.y,1);mask(scale.z,2);
    }
    template<class V> void restore(V& scale) const noexcept {
        auto undo=[&](float& v,unsigned axis){
            if(changed[axis] && v==std::copysign(.0001f,saved[axis]))v=saved[axis];
        };
        undo(scale.x,0);undo(scale.y,1);undo(scale.z,2);
    }
};

// Only anchor the native cape. A cloth renderer may already have hidden it
// with a scale mask, so leave both the flap rotations and scale alone.
struct CapeMount {
    int index{-1};
    Raw saved{},rest{};
    bool pinned{},entity{};
    void find(std::span<Node const> nodes,Layout const& layout,int hierarchy) noexcept {
        *this={};
        if(layout[Torso]<0)return;
        for(std::size_t i=0;i<nodes.size();++i) {
            auto const& node=nodes[i];
            if(!same(node.name,"cape") || (node.hierarchy!=-1 && node.hierarchy!=hierarchy))continue;
            if(node.parent==-2) {
                constexpr Raw pivot{0,0,3,0,0,0};
                bool matches=true;
                for(unsigned j=0;j<6;++j)matches&=std::abs(node.rest[j]-pivot[j])<=.002f;
                if(!matches)continue;
            }else if(node.parent!=layout[Torso])continue;
            if(index!=-1){index=-1;return;}
            index=int(i);
            rest=node.rest;
        }
    }
    Raw pin(Raw now) noexcept {
        for(unsigned j=0;j<3;++j) {
            if(!pinned || now[j]!=rest[j])saved[j]=now[j];
            now[j]=rest[j];
        }
        pinned=true;
        return now;
    }
    Raw restore(Raw now) const noexcept {
        if(pinned)for(unsigned j=0;j<3;++j)if(now[j]==rest[j])now[j]=saved[j];
        return now;
    }
};

inline bool identify(std::span<Node const> bones, int hierarchy, Layout& result) noexcept {
    if ((bones.size()!=17 && bones.size()!=22 && bones.size()!=26) || hierarchy < 0) return false;
    result.fill(-1);
    for (unsigned i=0; i<bones.size(); ++i) {
        for (unsigned j=0; j<Size; ++j) if (same(bones[i].name,names[j])) {
            if (result[j] != -1) return false;
            result[j] = int(i);
            break;
        }
    }
    for (auto i : result) if (i < 0) return false;
    float const itemZ = bones.size()==17 ? 1.f : 0.f;
    float const armY = std::abs(bones[result[ArmR]].rest[1]+2.5f)<.002f ? -2.5f : -2.f;
    constexpr float leg = 1.9f;
    std::array<Vec, Size> const offsets{{
        {0,-24,0},{0,12,0},{0,12,0},{},{-5,armY,0},{5,armY,0},
        {-leg,12,0},{leg,12,0},{-1,-7,itemZ},{1,-7,itemZ}}};
    for (unsigned j=0; j<Size; ++j) {
        auto const& b = bones[result[j]];
        int const parent = parents[j] < 0 ? -1 : result[parents[j]];
        // The native hierarchy can have an unresolved parent (-2). In that
        // case the complete rest signature still has to match stock.
        if ((b.parent!=-2 && b.parent!=parent) || (b.hierarchy!=-1 && b.hierarchy!=hierarchy)) return false;
        auto const p = offsets[j];
        Raw const rest{p.x,p.y,p.z,0,0,0};
        for (unsigned k=0; k<6; ++k) if (!(std::abs(b.rest[k]-rest[k])<.002f)) return false;
        for (float scale : {b.scale.x,b.scale.y,b.scale.z})
            if (!(std::abs(scale-1.f)<.002f)) return false;
    }
    return true;
}

inline Quat fromAngles(Raw const& raw) noexcept {
    float const y = radians(raw[4])*.5f, z = radians(raw[5])*.5f;
    return multiply({std::cos(z),0,0,std::sin(z)},
                    multiply({std::cos(y),0,std::sin(y),0},pitch(radians(raw[3]))));
}
inline Vec angles(Quat q) noexcept {
    constexpr float deg = 180.f / std::numbers::pi_v<float>;
    q = normalize(q);
    auto s = 2.f*(q.w*q.y-q.x*q.z);
    if (std::abs(s) > .999999f)
        return {0, std::copysign(90.f,s), 2.f*std::atan2(q.z,q.w)*deg};
    return {std::atan2(2.f*(q.w*q.x+q.y*q.z),1.f-2.f*(q.x*q.x+q.y*q.y))*deg,
            std::asin(s)*deg, std::atan2(2.f*(q.w*q.z+q.x*q.y),1.f-2.f*(q.y*q.y+q.z*q.z))*deg};
}

// Replace the native channels relative to their rest anchors, never add a
// second cycle to vanilla sprint/swim. Leave scale, held items and hats alone.
inline bool solve(Sample const& frame, Channels const& rest, Channels const& live, Channels& out) noexcept {
    if (!frame.applyBody || !(frame.blend > 0 && frame.blend <= 1)) return false;
    for (unsigned j=0; j<written; ++j) {
        Part part{};
        if (j==Root) part = frame.parts[Body];
        else if (j>=Skull) part = frame.parts[j-Skull+Head];
        auto const q = part.rotation;
        Quat target{q.w,-q.x,-q.y,q.z};
        Vec delta{-16.f*part.translation.x,16.f*part.translation.y,16.f*part.translation.z};
        if (j==Root) {
            // Translate to the Java 0.9-block pivot above the feet, apply
            // the root rotation, then translate back to the stock foot pivot.
            constexpr float height = .9f*16.f;
            auto offset = multiply(multiply(target,{0,0,-height,0}),{target.w,-target.x,-target.y,-target.z});
            delta.x -= offset.x;
            delta.y += height + offset.y;
            delta.z -= offset.z;
        }
        auto const& a = live[j];
        auto const& base = rest[j];
        auto blend = [&](unsigned k, float d) { return a[k]+frame.blend*(base[k]+d-a[k]); };
        if (frame.blend < 1.f) {
            auto current = fromAngles(a);
            auto relative = multiply({current.w,-current.x,-current.y,-current.z},target);
            target = multiply(current,fromIdentity(relative,frame.blend));
        }
        auto euler = angles(target);
        out[j] = {blend(0,delta.x),blend(1,delta.y),blend(2,delta.z),euler.x,euler.y,euler.z};
        for (float v : out[j]) if (!std::isfinite(v) || std::abs(v)>1024.f) return false;
    }
    return true;
}
} // namespace parcool::pose::rig
