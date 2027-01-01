#pragma once

#include "LedgeExit.h"
#include "LedgeScan.h"

namespace parcool {

struct Ledge {
    using Box=obstacle::Box;
    using Vector=obstacle::Vector;
    using Grip=LedgeScan::HangState;
    using Type=LedgeExit::Type;
    struct Keys {
        bool held{}, jump{}, backward{}, leftWall{};
        bool allowHang{}, allowClimb{}, allowCast{}, allowCrawl{}, epic{};
        float forward{}, left{}, yaw{}, speed{};
        bool inaction{};
    };
    struct Result {
        bool hasTarget{}, launch{}, low{};
        Vector target{}, velocity{};
    };
    bool hanging{}, started{};
    std::optional<Grip> contact;
    LedgeExit exit{};
    int age{};

    void reset() noexcept { *this=Ledge{}; }
    bool climbing() const {return exit.type!=Type::None && exit.type!=Type::Castaway;}
    bool controlling() const {return hanging || climbing();}
    static Vector gripMove(Grip const& state,Keys const& keys){
        auto const d=state.direction;
        auto const normal=d.asVec();
        auto const aim=Wall::aimFromYaw(keys.yaw);
        float speed=keys.speed;
        if(state.fullWall){
            float const dot=float(normal[0]*aim[0]+normal[2]*aim[2]);
            speed*=std::clamp((dot+.7071f)/(1.f+.7071f),0.f,1.f);
        }
        float const left=keys.left*speed, forward=keys.forward*speed;
        double const x=left*aim[2]+forward*aim[0];
        double const z=forward*aim[2]-left*aim[0];
        double const y=state.yCollisionDistance;
        if(d.protrusion){
            return {d.x*x>0?x:0.,y,d.z*z>0?z:0.};
        }
        if(d.x && d.z){
            double const along=x*normal[2]-z*normal[0];
            return {along*normal[2],y,-along*normal[0]};
        }
        return {d.x*.2+x,y,d.z*.2+z};
    }

    template<class Scan,class Clear>
    Result step(Input const& in, Motion& motion, Keys const& k, Vector feet, Box body, Vector delta,
                Scan&& scan,Clear&& clear){
        Result out;
        started=false;
        bool const pressed=k.jump && !wasJump;
        wasJump=k.jump;
        bool const hangReady=hangDelay.tick(hanging);
        bool const climbReady=climbDelay.tick(climbing());
        bool const castReady=castDelay.tick(exit.type==Type::Castaway);
        if(k.leftWall)cooldown=3;
        if(cooldown>0)--cooldown;
        bool const permitted=in.enabled && !in.spectator && !in.inFluid && !in.fallFlying &&
                             !in.flying && !motion.exhausted;
        bool const canHang=permitted && k.allowHang && !cooldown && !in.swimming && (in.standing || in.slowed);
        if(exit.type!=Type::None){
            bool const cast=exit.type==Type::Castaway;
            bool const ended=!permitted || (cast?(!k.allowCast || in.onGround || !in.standing):!k.allowClimb);
            if(ended || !exit.active(++age)){
                // Java gives the jump its lift on every stop. Paying with the
                // last stamina stops it after one tick, but still clears the ledge.
                if(exit.type==Type::Jump && in.enabled && !in.spectator && !in.flying && !in.fallFlying){
                    out.launch=true;
                    out.velocity=exit.stopVelocity(feet,delta);
                }
                exit.reset();
            }
        }else if(hanging && (!canHang || !k.held || !contact || pressed)){
            hanging=false;
            if(pressed && contact && permitted && !cooldown){
                auto const dir=contact->direction;
                bool const cast=LedgeExit::wantsCastaway(dir,Wall::aimFromYaw(k.yaw),k.backward);
                auto hand=contact->handBoundingBox;
                if(k.epic){
                    // Epic ParCool raises the request from the exact grip height.
                    hand.min[1]+=contact->yCollisionDistance;
                    hand.max[1]+=contact->yCollisionDistance;
                }
                bool const allowed=cast?(castReady && k.allowCast && in.standing && !in.onGround):
                                        (climbReady && k.allowClimb && !(k.epic && k.inaction));
                if(allowed && exit.select(cast,dir,hand,body,feet,k.allowCrawl,clear)){
                    age=0;
                    started=true;
                    motion.consume(in,cast?costs::castaway.start:costs::climb_up.start);
                    if(cast){
                        out.launch=true;
                        out.velocity=exit.velocity(0,feet,delta);
                    }
                }
            }
            contact.reset();
        }else if(canHang && k.held && (hanging || hangReady)){
            contact=scan();
            if(!hanging && contact){
                hanging=true;
                started=true;
            }
            // Java checks the last grip before refreshing the current one.
            if(hanging)motion.consume(in,costs::hang_on.working);
            if(contact){
                auto const move=gripMove(*contact,k);
                out.hasTarget=true;
                for(int i=0;i<3;++i)out.target[i]=feet[i]+move[i];
            }
        }
        if(climbing()){
            out.hasTarget=true;
            out.target=exit.point(age);
            out.low=exit.swimPose(age);
        }
        return out;
    }

private:
    bool wasJump{};
    int cooldown{};
    StartDelay hangDelay{}, climbDelay{}, castDelay{};
};
} // namespace parcool
