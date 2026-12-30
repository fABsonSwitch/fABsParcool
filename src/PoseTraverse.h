#pragma once

#include "Pose.h"
#include "PoseRender.h"

namespace parcool::pose {
// Transform.append rotates both the old offset and the old orientation.
inline void append(Part& p, Quat q, Vec shift={}) noexcept {
    auto t=p.translation;
    auto v=multiply(multiply(q,{0,t.x,t.y,t.z}),{q.w,-q.x,-q.y,-q.z});
    p.translation={v.x+shift.x,v.y+shift.y,v.z+shift.z};
    p.rotation=multiply(q,p.rotation);
}

inline float wallYaw(Wall::Direction d) noexcept {
    return std::atan2(-float(d.x),float(d.z))*(180.f/std::numbers::pi_v<float>);
}

// Sample the same Mth sine-table entry without storing a second table.
inline float tableSin(float a,bool cosine=false) noexcept {
    auto index=int(a*10430.378f+(cosine?16384.f:0.f)) & 65535;
    return float(std::sin(index*(2.*std::numbers::pi/65536.)));
}
inline Quat bob(float time) noexcept {
    float z=.5f*(.025f*tableSin(time*.09f,true)+.05f);
    return multiply({std::cos(z),0,0,std::sin(z)},pitch(.025f*tableSin(time*.067f)));
}
inline Quat mirrorBob(Quat q) noexcept { return {q.w,q.x,-q.y,-q.z}; }

// Two independent signed velocity progress providers. The Java cap is
// Math.min(dot,maximum), so reverse travel can exceed the positive limit.
struct BarBlend {
    using Axis=HangDown::Axis;
    Axis axis{};
    Phase across{};
    float time{};
    float oldLook{},look{},oldWeight{},weight{},oldAngle{},angle{},oldSpeed{},speed{};
    static constexpr double cosine=1.2246467991473532e-16f;

    static float orthogonal(Axis axis,float yaw) noexcept {
        auto v=obstacle::horizontal(yaw,1.);
        return unit((float(std::abs(v[axis==Axis::X?2:0]))-.5736f)/(.8129f-.5736f));
    }
    float tick(render::Jumps const& in,bool first) noexcept {
        if (first) *this={};
        time=in.tickTime;
        if (in.barAxis!=Axis::None) axis=in.barAxis;
        oldLook=first?in.ledgeLook:look;
        look=in.ledgeLook;
        oldWeight=weight;
        weight=ease(orthogonal(axis,look));
        oldAngle=in.barAxis==Axis::None?angle:in.oldAngle;
        oldSpeed=in.barAxis==Axis::None?speed:in.oldAngularSpeed;
        if (in.barAxis!=Axis::None) { angle=in.angle; speed=in.angularSpeed; }
        if (first) return 0;
        auto aim=Wall::aimFromYaw(look);
        double cap=horizontalLimit(in.movementSpeed);
        double forward=in.ledgeDx*aim[0]+in.ledgeDz*aim[2];
        double left=in.ledgeDx*(aim[0]*cosine+aim[2])+in.ledgeDz*(aim[2]*cosine-aim[0]);
        across.advance(4.5f*float((std::min)(left,cap)),12);
        return float((std::min)(forward,cap));
    }
    // HangDown.getBodyDirection uses the raw factor at the interpolated yaw.
    // The component blend instead interpolates the eased per-tick factors.
    float direction(float t) const noexcept {
        auto aim=Wall::aimFromYaw(look);
        float f=orthogonal(axis,oldLook+t*std::remainder(look-oldLook,360.f));
        float x=axis==Axis::X?1-f:f, z=axis==Axis::X?f:1-f;
        return std::atan2(aim[0]<0?x:-x,aim[2]<0?-z:z)*(180.f/std::numbers::pi_v<float>);
    }
    void swing(Keys& parts,float t,Quat limbBob) const noexcept {
        float a=std::lerp(oldAngle,angle,t);
        append(parts[Body],pitch(a),{0,.9f-1.1f*tableSin(a,true),-1.1f*tableSin(a)});
        append(parts[Head],pitch(-std::clamp(a*.25f,-.7853982f,.7853982f)));
        auto legs=pitch(-3.f*std::lerp(oldSpeed,speed,t));
        append(parts[LeftLeg],multiply(mirrorBob(limbBob),legs));
        append(parts[RightLeg],multiply(limbBob,legs));
    }
};

struct DescentBlend {
    struct Factors { float left{},right{},back{}; };
    Factors old{},now{};
    Phase side{};
    float time{};
    void tick(render::Jumps const& in,bool first) noexcept {
        if (first) *this={};
        else side.advance(3.5f*std::abs(in.dy),6);
        time=in.tickTime;
        old=now;
        if (!in.slideDown) return;
        auto wall=in.slideDown.asVec(), aim=Wall::aimFromYaw(in.ledgeLook);
        float away=-float(wall[0]*aim[0]+wall[2]*aim[2]);
        double tangent=(wall[0]*BarBlend::cosine+wall[2])*aim[0]+(wall[2]*BarBlend::cosine-wall[0])*aim[2];
        float amount=unit((away+1.f)/(1.f-.7071f));
        now={tangent>=0?amount:0.f,tangent<=0?amount:0.f,unit((away-.866f)/(1.f-.866f))};
    }
    Factors blend(float t) const noexcept {
        return {std::lerp(old.left,now.left,t),std::lerp(old.right,now.right,t),std::lerp(old.back,now.back,t)};
    }
};
} // namespace parcool::pose
