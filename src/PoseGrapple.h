#pragma once
#include "Pose.h"
#include "GrappleAdapter.h"

namespace parcool::pose {
// ParCool 4.0.2.0, grapple_group and the grapple_swing_body component.
// Rope direction points from the closest pivot towards the player's chest.
struct GrappleBlend {
    hook::Swing swing{};
    int age{},release{-1};
    float previous{},angle{};
    bool visible() const noexcept { return swing.active; }
    void update(hook::Swing const& next) noexcept {
        if(!next.active) {
            if(!visible())return;
            if(++release>=6)*this={};
            return;
        }
        if(!visible() || release>=0)*this={};
        else age=std::min(6,age+1);
        swing=next;
        previous=angle;
        if(!swing.attached)return;
        auto const& a=swing.acceleration;
        double radial=std::hypot(a[0],a[2]);
        auto target=float(std::atan2(-radial,.08+a[1]))*unit((float(radial)-.001f)/.009f);
        angle=std::lerp(previous,target,.5f);
    }
    Sample sample(View view) const noexcept {
        if(!visible() || view.firstPerson || !view.animationEnabled || view.passenger || view.fallFlying)return {};
        float t=unit(view.partial);
        float mix=release<0 ? ease((age+t)/6.f) : ease(1.f-(release+t)/6.f);
        Sample result{{},mix>=.99f?1.f:mix,true};
        auto& parts=result.parts;
        constexpr float pi=std::numbers::pi_v<float>;
        auto const& a=swing.acceleration;
        float axis=radians(view.bodyYaw)+float(std::atan2(a[0],a[2]))+pi*.5f;
        auto lean=[&](float factor) {
            float half=std::lerp(previous,angle,t)*factor*.5f;
            return Quat{std::cos(half),std::sin(half)*std::sin(axis),0,std::sin(half)*std::cos(axis)};
        };
        parts[Body].rotation=lean(1.f);
        parts[Head].rotation=lean(-.5f);
        parts[RightLeg].rotation=parts[LeftLeg].rotation=lean(.5f);
        auto const& d=swing.direction;
        float yaw=std::remainder(radians(view.bodyYaw)+float(std::atan2(-d[0],-d[2])),2.f*pi);
        float rise=-float(std::atan2(d[1],std::hypot(d[0],d[2])));
        if(std::abs(yaw)>pi*.5f)rise=-pi-rise;
        auto aim=multiply(lean(-1.f),pitch(rise));
        auto arm=[&](float offset){
            Quat turn{std::cos(offset*.5f),0,std::sin(offset*.5f),0};
            return multiply(multiply(aim,turn),pitch(pi*.5f));
        };
        parts[RightArm].rotation=arm(pi*.125f);
        parts[LeftArm].rotation=arm(-pi*.25f);
        return result;
    }
};
} // namespace parcool::pose
