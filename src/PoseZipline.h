#pragma once
#include "PoseTraverse.h"

namespace parcool::pose {
// ride_zipline_group combines a static arm grip with two coded swing
// components and independent leg bob. Orient the swing relative to body yaw.
struct ZiplineBlend {
    obstacle::Vector axis{};
    int age{},release{-1};
    float angle{},previous{};
    bool visible() const noexcept {return axis[0]!=0. || axis[2]!=0.;}
    void update(render::Jumps const& input) noexcept {
        if(!input.riding) {
            if(!visible())return;
            previous=angle;
            if(++release>=6)*this={};
            return;
        }
        if(!visible() || release>=0)*this={};
        else age=(age+1)%1000000;
        axis=input.cableAxis;
        previous=angle;
        angle=input.rideAngle;
    }
    Sample sample(View view,Keys const& arms) const noexcept {
        if(!visible() || view.firstPerson || !view.animationEnabled || view.passenger || view.fallFlying)return {};
        float t=unit(view.partial);
        float blend=ease((age+t)/6.f);
        if(release>=0)blend=ease(float(std::min(age+1,6))/6.f)*ease(1.f-(release+t)/6.f);
        Sample result{arms,blend,true};
        auto& parts=result.parts;
        for(auto arm:{LeftArm,RightArm})parts[arm].rotation=normalize(parts[arm].rotation);
        auto yaw=radians(view.bodyYaw)+float(std::atan2(axis[0],axis[2]))+std::numbers::pi_v<float>*.5f;
        auto swing=[&](float factor){
            auto half=std::lerp(previous,angle,t)*factor*.5f;
            return Quat{std::cos(half),std::sin(half)*std::sin(yaw),0,std::sin(half)*std::cos(yaw)};
        };
        parts[Body].rotation=swing(1.f);
        parts[Head].rotation=swing(-.5f);
        auto step=bob(float(age+std::max(0,release))+t);
        parts[LeftLeg].rotation=multiply(mirrorBob(step),parts[Body].rotation);
        parts[RightLeg].rotation=multiply(step,parts[Body].rotation);
        return result;
    }
};
}
