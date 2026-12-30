#pragma once
#include "GrappleTarget.h"

namespace parcool::grapple {

enum class Phase { Idle, Flying, Attached, Retracting };
struct Input {
    Aim aim;
    Point feet{}, horizontalLook{};
    double gravity=.08;
    float forward{}, left{};
    bool held{}, attackPressed{}, jumpPressed{}, use{}, sneak{};
    bool fluid{}, passenger{}, fallFlying{}, flying{}, spectator{}, grounded{};
    bool horizontalCollision{}, verticalCollision{}, anchorGone{};
};

struct Rope {
    Point anchor{}, pivot{};
    double total{}, wrapped{};
    double freeLength() const { return std::max(.6,total-wrapped); }
    void setFree(double d) { total=wrapped+std::max(.6,d); }
};

struct Grapple {
    Phase phase=Phase::Idle;
    std::optional<Hit> target;
    Rope rope;
    Point velocity{}, previous{}, planned{}, delta{}, acceleration{};
    int ticks{}, duration{}, attachedTicks{}, momentumTicks{};
    double tension{}, momentumCap{};
    bool pulling{};
    int unresolved{};

    float progress(float partial) const {
        if (phase==Phase::Idle) return 0;
        if (phase==Phase::Attached) return 1;
        float time=float(ticks)+partial;
        float flight=float(std::max(1,duration));
        return std::clamp(phase==Phase::Flying ? time/flight : 1.f-2.f*(time-flight)/flight,0.f,1.f);
    }

    void fire(Aim const& aim,std::optional<Hit> hit,Rules const& cfg) {
        *this=Grapple{};
        target=hit;
        rope.anchor=rope.pivot=hit ? hit->point : add(aim.eye,scale(aim.look,cfg.maxRange));
        duration=std::clamp(int(std::ceil(length(sub(rope.anchor,aim.eye))/cfg.hookSpeed)),2,12);
        phase=Phase::Flying;
    }

    bool canStay(Input const& in,Rules const& cfg) const {
        auto body=attachment(in.feet);
        if (in.passenger || in.fallFlying || in.anchorGone || length(sub(body,rope.anchor))>cfg.maxRange*1.2 ||
            (cfg.maxTension>0 && tension>cfg.maxTension)) return false;
        auto error=sub(body,planned);
        return in.horizontalCollision || in.verticalCollision || dot(error,error)<=4.;
    }

    std::optional<Point> stop(Input const& in,Rules const& cfg,bool boost) {
        std::optional<Point> out;
        if (phase==Phase::Attached) {
            auto release=velocity;
            if (boost) release=clampSpeed(add(release,{0.,cfg.boost,0.}),cfg.maxSpeed);
            if (in.fluid) release=scale(release,.25);
            momentumTicks=cfg.keepTicks;
            momentumCap=length({release[0],0.,release[2]});
            out=release;
        }
        phase=Phase::Idle;
        target.reset();
        rope={};
        delta={};
        return out;
    }

    std::optional<Point> momentum(Input const& in,Rules const& cfg) {
        if (!momentumTicks) return {};
        if (phase!=Phase::Idle || in.grounded || in.horizontalCollision || in.fluid || in.fallFlying || in.flying) {
            momentumTicks=0;
            return {};
        }
        --momentumTicks;
        auto v=in.aim.velocity;
        double speed=length({v[0],0.,v[2]});
        if (speed<1.e-4) return {};
        momentumCap*=cfg.momentumDrag;
        double s=std::min(cfg.momentumDrag/.91,momentumCap/speed);
        if (s<=1.) return {};
        return Point{v[0]*s,v[1],v[2]*s};
    }

    Point winch(Input const& in,Rules const& cfg,Point radial,Point pos,double dt) {
        double d=length(sub(pos,rope.pivot));
        if (in.sneak) {
            double limit=std::min(cfg.maxRange-rope.wrapped,d+2.);
            rope.setFree(std::min(limit,rope.freeLength()+cfg.reelOut*dt));
            return {};
        }
        if (!in.use || d<=cfg.minLength) return {};
        rope.setFree(std::max(cfg.minLength,std::min(rope.freeLength(),d)));
        pulling=true;
        Point toward=scale(radial,-1.);
        double slope=std::clamp(std::abs(toward[1]/(length(toward)+1.e-5)),0.,1.);
        double force=cfg.pullStrength+std::max(0.,in.gravity*toward[1]);
        return scale(toward,force*(1.+slope*(.2-1.)));
    }

    static Point steering(Input const& in,Rules const& cfg,Point radial,Point v) {
        auto forward=in.horizontalLook;
        // Vec3.yRot receives a float angle in Java.
        constexpr float angle=std::numbers::pi_v<float>*.5f;
        double s=std::sin(angle),c=std::cos(angle);
        Point left{forward[0]*c+forward[2]*s,forward[1],forward[2]*c-forward[0]*s};
        auto move=add(scale(forward,in.forward),scale(left,in.left));
        double speed=length(move);
        if (speed<.1) return {};
        if (speed>1.) {
            move=scale(move,1./speed);
            speed=1.;
        }
        auto force=scale(move,cfg.control);
        if (cfg.assist>0) {
            double below=std::clamp(-radial[1],0.,1.);
            auto tangent=tangential(v,radial);
            double magnitude=length(tangent);
            if (below>0 && magnitude>1.e-4) {
                double room=std::clamp(1.-magnitude/cfg.maxSpeed,0.,1.);
                force=add(force,scale(tangent,cfg.control*cfg.assist*speed*below*room/magnitude));
            }
        }
        return tangential(force,radial);
    }

    // Geometry updates the pivot and wrapped length from the current block
    // shapes. Contact search uses the same pivot as the initial sweep.
    template<class Geometry>
    Point swing(Input const& in,Rules const& cfg,Geometry& world) {
        auto start=attachment(in.feet);
        if (attachedTicks>0) velocity=reconcile(velocity,delta,sub(start,previous));
        previous=start;
        int steps=std::max(1,cfg.substeps);
        double dt=1./steps;
        double drag=std::pow(cfg.drag,dt);
        double compliance=cfg.compliance+.02*std::clamp(1.-attachedTicks/3.,0.,1.);
        tension=0;
        pulling=false;
        unresolved=0;
        Point pos=start,v=velocity;
        for (int i=0;i<steps;++i) {
            world.update(rope,pos,cfg,i==0);
            auto radial=direction(rope.pivot,pos);
            if (!i && cfg.damping>0) v=sub(v,scale(tangential(v,radial),cfg.damping));
            auto force=add({0.,-in.gravity,0.},steering(in,cfg,radial,v));
            force=add(force,winch(in,cfg,radial,pos,dt));
            if (cfg.airResistance>0) force=sub(force,scale(v,cfg.airResistance*length(v)));
            auto next=substep(pos,v,rope.pivot,rope.freeLength(),force,drag,dt,compliance);
            tension=std::max(tension,next.tension);
            if (!world.clear(rope.pivot,next.position)) {
                auto contact=contactBoundary(world,rope.pivot,pos,next.position);
                world.update(rope,contact,cfg,false);
                if (!world.clear(rope.pivot,next.position)) ++unresolved;
            }
            pos=next.position;
            v=next.velocity;
            if (pulling) {
                auto normal=direction(rope.pivot,pos);
                double inward=-dot(v,normal);
                if (inward>cfg.pullLimit) v=add(v,scale(normal,inward-cfg.pullLimit));
            }
        }
        auto displacement=clampSpeed(sub(pos,start),cfg.maxSpeed);
        if (in.fluid) displacement=scale(displacement,.25);
        velocity=clampSpeed(v,cfg.maxSpeed);
        acceleration=sub(displacement,delta);
        delta=displacement;
        planned=add(start,delta);
        ++attachedTicks;
        return delta;
    }

    // No override while the hook is in flight. Never treat a missed ray as
    // a valid block, even though its visual tip flies out to maximum range.
    template<class Geometry>
    std::optional<Point> step(Input const& in,Rules const& cfg,Geometry& world) {
        if (phase==Phase::Idle) {
            if (in.held && in.attackPressed && !in.spectator && !in.flying) {
                fire(in.aim,find(world,in.aim,cfg),cfg);
                return {};
            }
            return momentum(in,cfg);
        }
        if (!in.held || in.jumpPressed || in.attackPressed) return stop(in,cfg,in.held && in.jumpPressed);
        ++ticks;
        if (phase==Phase::Flying && ticks>=duration) {
            if (!target) phase=Phase::Retracting;
            else {
                phase=Phase::Attached;
                rope.total=std::min(cfg.maxRange,length(sub(attachment(in.feet),rope.anchor))+.05);
                velocity=in.aim.velocity;
                return swing(in,cfg,world);
            }
        }
        if (phase==Phase::Retracting && ticks*2>=duration*3) return stop(in,cfg,false);
        if (phase!=Phase::Attached) return {};
        if (!canStay(in,cfg)) return stop(in,cfg,false);
        return swing(in,cfg,world);
    }
};
} // namespace parcool::grapple
