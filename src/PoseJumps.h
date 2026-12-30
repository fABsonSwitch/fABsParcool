#pragma once

#include "Pose.h"
#include "Dive.h"
#include "LedgeScan.h"
#include "PoseRender.h"
#include "PoseTraverse.h"

namespace parcool::pose {
enum class Jump : unsigned {
    Back, Front, Side, Stride, Charging, Launch, Long,
    Slide, Kong, Dash, Speed, Reverse, DodgeFront, DodgeBack, DodgeSide,
    WallJump, WallRun, Roll, Tap, Horizontal, Diving, AirDive, Entry,
    Sky, SkyForward, SkyBack, SkyLeft, HideLow, HideTall,
    Hang, HangSide, HangBack, Climb, ClimbJump, Castaway,
    Bar, BarAcross, BarForward, BarBackward, Pole, Descent, DescentSide, Count
};
using JumpClips = std::array<std::span<Keys const>,unsigned(Jump::Count)>;

struct Timing {
    int duration, in, out;
    float maximum, rate;
};
// The group clock, animation progress, and fade durations are independent.
constexpr std::array<Timing,unsigned(Jump::Count)> timing{{
    {16,2,6,14,1}, {14,2,4,15,1.071f}, {14,2,4,12,1}, {14,2,5,13,1},
    {0,0,5,10,0}, {15,0,5,13,1}, {26,0,6,30,1.5f},
    {0,6,8,8,1.75f}, {13,0,4,15,1.2f}, {15,0,4,15,1.2f},
    {15,0,6,15,1}, {15,0,6,15,1},
    {16,2,4,20,1.5f}, {17,2,3,20,1.25f}, {16,5,2,25,1.75f},
    {13,1,4,15,1.2f}, {12,1,4,15,1.25f}, {12,2,4,10,1}, {13,0,4,10,1},
    {0,6,7,14,4.2f},
    {0,4,3,10,0}, {0,9,3,10,0}, {9,1,4,7,1},
    {0,8,8,10,.6f}, {}, {}, {}, // Directional clips share this clock.
    {0,4,5,10,.5f}, {0,4,5,10,0},
    {0,5,5,30,11}, {}, {}, // Side and back are static HangOn components.
    {0,3,5,30,2.31f}, {22,3,5,28,1.5f}, {14,1,5,12,1},
    {0,4,8,12,4.5f}, {}, {16,4,5,14,1}, {14,4,5,15,1.071f}, {0,3,5,12,3.8f},
    {0,5,5,10,4.5f}, {}
}};

// HangOn.AnimationData updates once per tick. The four SimpleBlendFactors
// interpolate independently while the body follows the interpolated wall normal.
struct HangBlend {
    using Factors=LedgeScan::AnimationData;
    Factors old{}, now{};
    float previousYaw{}, yaw{};
    void tick(render::Jumps const& input,bool first) noexcept {
        if (first) *this={};
        previousYaw=first?input.ledgeYaw:yaw;
        yaw=input.ledgeYaw;
        old=now;
        float wall=radians(yaw);
        LedgeScan::HangState state{};
        state.direction={int(std::round(-std::sin(wall))),int(std::round(std::cos(wall)))};
        state.fullWall=input.fullWall && std::isfinite(input.ledgeLook);
        now=LedgeScan::animation(state,input.ledgeLook,{input.ledgeDx,0,input.ledgeDz},old.movementLeft);
    }
    float direction(float partial) const noexcept {
        float a=radians(previousYaw),b=radians(yaw);
        float x=std::lerp(std::sin(a),std::sin(b),partial);
        float z=std::lerp(std::cos(a),std::cos(b),partial);
        if (x*x+z*z<1.e-8f) return 0;
        return std::atan2(x,z)*(180.f/std::numbers::pi_v<float>);
    }
};

struct JumpTrack {
    Jump action{};
    bool mirror{};
    int age{}, release{-1};
    float previous{}, current{}, facing{};
    float initial{}, forward{}, left{};

    void descent(render::Jumps const& input) noexcept {
        if (action==Jump::Sky) {
            forward=input.leanForward;
            left=input.leanLeft;
        } else {
            initial=input.diveInitial;
            previous=input.divePrevious;
            current=input.diveCurrent;
        }
    }

    Timing rule() const noexcept { return timing[unsigned(action)]; }
    void charge(render::Jumps const& input) noexcept {
        previous=unit(input.oldCharge)*10.f;
        current=unit(input.charge)*10.f;
    }
    bool advance(bool grounded, render::Jumps const& input) noexcept {
        auto const spec=rule();
        if (spec.duration && ++age>=spec.duration) return false;
        if (action==Jump::Charging) {
            if (!input.charging && release<0) release=0;
            charge(input);
        } else if (action==Jump::Diving || action==Jump::AirDive || action==Jump::Sky) {
            bool const sky=action==Jump::Sky;
            bool const active=sky ? input.sky : input.diving && (action==Jump::AirDive)==input.airDive;
            if (!active && release<0) release=0;
            if (release<0) descent(input);
            if (age<spec.in) ++age;
            if (sky) {
                previous=Phase::wrap(current,spec.maximum);
                current=previous+spec.rate;
            }
        } else if (action==Jump::HideLow || action==Jump::HideTall) {
            if ((!input.hiding || input.hideStanding!=(action==Jump::HideTall)) && release<0) release=0;
            if (age<spec.in) ++age;
            previous=Phase::wrap(current,spec.maximum);
            current=previous+spec.rate;
        } else if (action==Jump::Pole || action==Jump::Descent) {
            auto const normal=action==Jump::Pole?input.pole:input.slideDown;
            if (!normal && release<0) release=0;
            if (normal) facing=wallYaw(normal);
            if (age<spec.in) ++age;
            previous=Phase::wrap(current,spec.maximum);
            current=previous+spec.rate*(action==Jump::Pole?input.dy:std::abs(input.dy));
        } else if (action==Jump::Bar) {
            if (input.barAxis==HangDown::Axis::None && release<0) release=0;
            if (age<spec.in) ++age;
        } else if (action==Jump::Hang || action==Jump::Climb) {
            bool const hang=action==Jump::Hang;
            bool const active=hang?input.hanging:input.climbing && !input.climbJump;
            if ((!active || !std::isfinite(input.ledgeYaw)) && release<0) release=0;
            if (age<spec.in) ++age;
            previous=hang?Phase::wrap(current,spec.maximum):current;
            current=hang?previous+spec.rate*input.horizontalDistance:(std::min)(spec.maximum,current+spec.rate);
        } else if (action==Jump::Slide || action==Jump::Horizontal) {
            bool const wall=action==Jump::Horizontal;
            bool const active=wall ? input.horizontalWall && std::isfinite(input.horizontalYaw) : input.slide;
            if (!active && release<0) release=0;
            if (wall && release<0) facing=input.horizontalYaw;
            if (age<spec.in) ++age;
            previous=Phase::wrap(current,spec.maximum);
            current=previous+spec.rate*(wall ? input.horizontalDistance : 1.f);
        } else {
            // Vault and Dodge have independent one-shot groups. Only the
            // trick and long jump sets terminate early on touching ground.
            if (grounded && (action<=Jump::Stride || action==Jump::Long) && release<0) release=0;
            previous=current;
            current=(std::min)(spec.maximum,current+spec.rate);
        }
        return release<0 || ++release<spec.out;
    }
    float weight(float partial) const noexcept {
        auto const spec=rule();
        auto const t=float(age)+unit(partial);
        float blend=1.f;
        if (release>=0) blend=ease(1.f-(float(release)+unit(partial))/float(spec.out));
        else if (spec.in && t<float(spec.in)) blend=ease(t/float(spec.in));
        else if (spec.duration && t>=float(spec.duration-spec.out))
            blend=ease((float(spec.duration)-t)/float(spec.out));
        return blend>=.99f ? 1.f : blend;
    }
    Sample sample(JumpClips const& clips,View view,HangBlend const& hang={},BarBlend const& bar={},
                  DescentBlend const& slide={}) const noexcept {
        auto const clip=clips[unsigned(action)];
        if ((clip.empty() && action!=Jump::HideTall) || view.fallFlying || view.passenger || !view.animationEnabled ||
            (view.firstPerson && !view.fpvEnabled)) return {};
        auto at=previous+unit(view.partial)*(current-previous);
        if (action==Jump::Slide || action==Jump::Horizontal || action==Jump::Sky ||
            action==Jump::HideLow || action==Jump::Hang || action==Jump::Bar || action==Jump::Pole || action==Jump::Descent)
            at=Phase::wrap(at,rule().maximum);
        if (action==Jump::Diving || action==Jump::AirDive) at=rule().maximum*Dive::progress(initial,at);
        Sample result{{},weight(view.partial),!view.firstPerson};
        constexpr std::array<Bone,Count> reflected{Body,Head,LeftArm,RightArm,LeftLeg,RightLeg};
        for (unsigned i=0;i<Count;++i) {
            auto& p=result.parts[i];
            if (action!=Jump::HideTall) p=channel(clip,mirror?reflected[i]:Bone(i),at);
            if (mirror) {
                p.translation.x=-p.translation.x;
                p.rotation.y=-p.rotation.y;
                p.rotation.z=-p.rotation.z;
            }
            p.rotation=normalize(p.rotation);
            if (action==Jump::Sky || action==Jump::Hang || action==Jump::Bar || action==Jump::Descent) {
                auto lean=[&](Jump component,float amount,bool flip,float phase=-1.f) {
                    auto const layer=clips[unsigned(component)];
                    if (!(amount>0) || layer.empty()) return;
                    auto target=channel(layer,flip?reflected[i]:Bone(i),phase<0?at:phase);
                    auto& t=target.translation;
                    auto q=normalize(target.rotation);
                    if (flip) { t.x=-t.x; q.y=-q.y; q.z=-q.z; }
                    auto& v=p.translation;
                    v.x+=amount*(t.x-v.x);
                    v.y+=amount*(t.y-v.y);
                    v.z+=amount*(t.z-v.z);
                    auto& r=p.rotation;
                    auto const delta=multiply({r.w,-r.x,-r.y,-r.z},q);
                    r=multiply(r,fromIdentity(delta,amount));
                };
                if (action==Jump::Sky) {
                    lean(forward>0?Jump::SkyForward:Jump::SkyBack,std::abs(forward),false);
                    lean(Jump::SkyLeft,std::abs(left),left<0);
                } else if (action==Jump::Bar) {
                    auto const t=unit(view.partial);
                    lean(Jump::BarAcross,std::lerp(bar.oldWeight,bar.weight,t),false,bar.across.at(t,12));
                } else if (action==Jump::Descent) {
                    float const t=unit(view.partial);
                    auto const blend=slide.blend(t);
                    float const side=slide.side.at(t,6);
                    lean(Jump::DescentSide,blend.left,false,side);
                    if (i==LeftArm && blend.left>0)
                        append(p,fromIdentity(mirrorBob(bob(slide.time+t)),blend.left));
                    lean(Jump::DescentSide,blend.right,true,side);
                    if (i==RightArm && blend.right>0)
                        append(p,fromIdentity(bob(slide.time+t),blend.right));
                    lean(Jump::HangBack,blend.back,false,0);
                } else {
                    auto blend=[&](float HangBlend::Factors::* member) {
                        return std::lerp(hang.old.*member,hang.now.*member,unit(view.partial));
                    };
                    lean(Jump::Hang,blend(&HangBlend::Factors::movementLeft),true);
                    lean(Jump::HangSide,blend(&HangBlend::Factors::leftToWall),false);
                    lean(Jump::HangSide,blend(&HangBlend::Factors::rightToWall),true);
                    lean(Jump::HangBack,blend(&HangBlend::Factors::backToWall),false);
                }
            }
        }
        if (action==Jump::Bar) bar.swing(result.parts,unit(view.partial),bob(bar.time+unit(view.partial)));
        bool directed=action==Jump::Descent || action==Jump::Pole || action==Jump::Bar ||
                      action==Jump::BarForward || action==Jump::BarBackward ||
                      action==Jump::Hang || action==Jump::Climb || action==Jump::ClimbJump ||
                      action==Jump::Slide || action==Jump::Horizontal || action==Jump::HideLow || action==Jump::HideTall ||
                      (action>=Jump::DodgeFront && action<=Jump::DodgeSide);
        auto const target=action==Jump::Hang ? hang.direction(unit(view.partial)) :
            action==Jump::Bar ? bar.direction(unit(view.partial)) :
            action==Jump::BarForward || action==Jump::BarBackward ? view.headYaw : directed ? facing : view.headYaw;
        auto const angle=.5f*radians(view.bodyYaw-target);
        Quat yaw{std::cos(angle),0,std::sin(angle),0};
        if (action==Jump::Horizontal) {
            // This group applies the body lock before the authored clip.
            auto& q=result.parts[Body].rotation;
            q=multiply(q,yaw);
        } else if (action==Jump::Charging || action==Jump::Launch || action==Jump::Sky || directed) {
            // lock_body is appended after the pose, including its translation.
            auto& body=result.parts[Body];
            auto const p=body.translation;
            auto const moved=multiply(multiply(yaw,{0,p.x,p.y,p.z}),{yaw.w,0,-yaw.y,0});
            body.translation={moved.x,moved.y,moved.z};
            body.rotation=multiply(yaw,body.rotation);
        } else if (action==Jump::Long || action==Jump::Tap) {
            // lock_head_front precedes the authored long jump or tap landing.
            auto& q=result.parts[Head].rotation;
            q=multiply(q,multiply(yaw,pitch(radians(-view.pitchDegrees))));
        }
        return result;
    }
};

inline Sample overlay(Sample base, Sample const& upper) noexcept {
    if (!(upper.blend>0)) return base;
    if (!(base.blend>0) || upper.blend>=1.f) return upper;
    for (unsigned i=0;i<Count;++i) {
        auto& part=base.parts[i];
        auto const& added=upper.parts[i];
        auto& a=part.translation;
        auto const& b=added.translation;
        a.x+=upper.blend*(b.x-a.x);
        a.y+=upper.blend*(b.y-a.y);
        a.z+=upper.blend*(b.z-a.z);
        auto& q=part.rotation;
        auto const delta=multiply({q.w,-q.x,-q.y,-q.z},added.rotation);
        q=multiply(q,fromIdentity(delta,upper.blend));
    }
    base.blend=(std::max)(base.blend,upper.blend);
    return base;
}

// One working set per Java animation ID. Forward's four entries share one ID.
struct JumpStack {
    std::array<JumpTrack,unsigned(Jump::Count)> tracks{};
    unsigned count{};
    HangBlend hang{};
    BarBlend bar{};
    DescentBlend slide{};
    bool jumpingUp{};

    void step(bool grounded, render::Jumps const& input, unsigned choice, bool crawling=false) noexcept {
        unsigned kept{};
        for (unsigned i=0;i<count;++i) {
            if ((!crawling || tracks[i].action==Jump::Slide) && tracks[i].advance(grounded,input))
                tracks[kept++]=tracks[i];
        }
        count=kept;
        if (input.slide && std::isfinite(input.slideYaw)) {
            bool sliding=false;
            for (unsigned i=0;i<count;++i)
                if (tracks[i].action==Jump::Slide && tracks[i].release<0) sliding=true;
            if (!sliding) start(Jump::Slide,false,input);
        }
        if (crawling) { jumpingUp=false; return; }
        if (input.horizontalWall && std::isfinite(input.horizontalYaw)) {
            bool active=false;
            for (unsigned i=0;i<count;++i)
                if (tracks[i].action==Jump::Horizontal && tracks[i].release<0) active=true;
            if (!active) start(Jump::Horizontal,input.horizontalMirror,input);
        }
        if (input.longJump) start(Jump::Long,false,input);
        auto sustain=[&](Jump action) {
            for (unsigned i=0;i<count;++i)
                if (tracks[i].action==action && tracks[i].release<0) return;
            start(action,false,input);
        };
        if (input.hanging && std::isfinite(input.ledgeYaw)) {
            sustain(Jump::Hang);
            for (unsigned i=0;i<count;++i) if (tracks[i].action==Jump::Hang)
                hang.tick(input,tracks[i].age==0);
        } else {
            hang.old=hang.now;
            hang.previousYaw=hang.yaw;
        }
        if (!input.climbing) jumpingUp=false;
        if (std::isfinite(input.ledgeYaw)) {
            if (input.climbJump && !jumpingUp) {
                start(Jump::ClimbJump,false,input);
                jumpingUp=true;
            } else if (input.climbing && !jumpingUp) sustain(Jump::Climb);
        }
        if (input.castaway) start(Jump::Castaway,false,input);
        if (input.barAxis!=HangDown::Axis::None) sustain(Jump::Bar);
        for (unsigned i=0;i<count;++i) if (tracks[i].action==Jump::Bar) {
            auto& track=tracks[i];
            float const distance=bar.tick(input,track.age==0);
            track.previous=Phase::wrap(track.current,track.rule().maximum);
            track.current=track.previous+track.rule().rate*distance;
        }
        if (input.barJump) start(input.angularSpeed>0?Jump::BarForward:Jump::BarBackward,false,input);
        if (input.pole) sustain(Jump::Pole);
        if (input.slideDown) sustain(Jump::Descent);
        for (unsigned i=0;i<count;++i) if (tracks[i].action==Jump::Descent)
            slide.tick(input,tracks[i].age==0);
        if (input.diving) sustain(input.airDive?Jump::AirDive:Jump::Diving);
        if (input.sky) sustain(Jump::Sky);
        if (input.divedIntoWater) start(Jump::Entry,false,input);
        if (input.hiding && std::isfinite(input.hideYaw)) sustain(input.hideStanding?Jump::HideTall:Jump::HideLow);
        using Type=TrickJump::Type;
        switch (input.trick) {
        case Type::Back: start(Jump::Back,false,input); break;
        case Type::Forward:
            // The source list has two front flips, one side flip and one mirror.
            start((choice&3)<2 ? Jump::Front : Jump::Side,(choice&3)==3,input);
            break;
        case Type::Stride: start(Jump::Stride,input.strideMirror,input); break;
        default: break;
        }
        if (input.charging) {
            bool hasCharge=false;
            for (unsigned i=0;i<count;++i)
                if (tracks[i].action==Jump::Charging && tracks[i].release<0) hasCharge=true;
            if (!hasCharge) start(Jump::Charging,false,input);
        }
        if (input.chargeJump) start(Jump::Launch,false,input);
        if (input.vault) {
            using V=Vault::Type;
            if (*input.vault==V::Forward) start((choice&1)?Jump::Dash:Jump::Kong,false,input);
            else if (*input.vault==V::Left || *input.vault==V::Right)
                start((choice&1)?Jump::Reverse:Jump::Speed,*input.vault==V::Right,input);
        }
        if (input.dodge && std::isfinite(input.dodgeYaw)) {
            using D=Dodge::Animation;
            switch (*input.dodge) {
            case D::Back: start(Jump::DodgeBack,false,input); break;
            case D::Front: start(Jump::DodgeFront,false,input); break;
            case D::Right: case D::Left: start(Jump::DodgeSide,*input.dodge==D::Left,input); break;
            }
        }
        if (input.wallJump) start(Jump::WallJump,input.wallMirror,input);
        if (input.wallRun) start(Jump::WallRun,false,input);
        if (input.breakfall) start(input.roll?Jump::Roll:Jump::Tap,false,input);
    }
    Sample compose(Sample base, JumpClips const& clips, View view) const noexcept {
        for (unsigned i=0;i<count;++i) base=overlay(base,tracks[i].sample(clips,view,hang,bar,slide));
        return base;
    }
private:
    void start(Jump action, bool mirror, render::Jumps const& input) noexcept {
        auto id=[](Jump j) {
            if (j==Jump::Side) return Jump::Front;
            if (j==Jump::Dash) return Jump::Kong;
            if (j==Jump::Reverse) return Jump::Speed;
            return j;
        };
        for (unsigned i=0;i<count;++i) if (id(tracks[i].action)==id(action)) {
            for (unsigned k=i+1;k<count;++k) tracks[k-1]=tracks[k];
            --count;
            break;
        }
        if (count>=tracks.size()) return;
        auto& track=tracks[count++];
        track={action,mirror};
        if (action==Jump::Charging) track.charge(input);
        if (action==Jump::Diving || action==Jump::AirDive || action==Jump::Sky) track.descent(input);
        if (action==Jump::Slide) track.facing=input.slideYaw;
        if (action==Jump::HideTall || action==Jump::HideLow) track.facing=input.hideYaw;
        if (action==Jump::Horizontal) track.facing=input.horizontalYaw;
        if (action==Jump::Pole) track.facing=wallYaw(input.pole);
        if (action==Jump::Descent) track.facing=wallYaw(input.slideDown);
        if (action==Jump::Climb || action==Jump::ClimbJump) track.facing=input.ledgeYaw;
        if (action>=Jump::DodgeFront && action<=Jump::DodgeSide) track.facing=input.dodgeYaw;
    }
};
} // namespace parcool::pose
