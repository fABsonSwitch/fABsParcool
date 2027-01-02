#pragma once
#include "ZiplineConnections.h"
#include "Motion.h"

namespace parcool::zipline {
struct Rider {
    static constexpr bool allowed(Input const& input, Motion const& state) noexcept {
        // RideZipline accepts standing and crouching while airborne, even in fluid.
        return input.enabled && !input.spectator && !input.flying && !input.fallFlying
            && !input.onGround && !input.swimPose && !state.exhausted;
    }
    // Charge one local working tick only after collision-aware movement succeeds.
    bool commitMove(bool moved,Input const& input,Motion& state) {
        if(!endpoints)return false;
        if(!moved){stop(true);return false;}
        state.consume(input,costs::ride_zipline.working);
        return true;
    }
    struct Dust { Point position,velocity; };
    struct Frame {
        Point feet{},velocity{},look{};
        double width{.6},height{1.8},gravity{.08},speedRatio{1.};
        float forward{},left{};
        bool held{},jump{},jumpPressed{},collision{},fluid{};
    };
    std::optional<std::pair<Cell,Cell>> endpoints;
    Ride motion{};
    unsigned idle{6};
    bool collided{},powered{};
    Point axis{};
    float angle{};
    float slope{};

    // RideZipline samples the last tick's hand position, before the new
    // movement step. Displacement is current minus previous in Bedrock.
    std::optional<Dust> dust(Point feet,Point delta,double standingHeight) const {
        if(!powered || !endpoints)return {};
        Point origin=add(feet,scale(delta,-1.));
        origin[1]+=1.1*standingHeight;
        return Dust{origin,{.5*delta[0], .25+.5*std::hypot(delta[0],delta[2])*slope, .5*delta[2]}};
    }

    void stop(bool hit=false) {
        if(endpoints){idle=0;collided=hit;}
        endpoints.reset();
        powered=false;
    }
    std::optional<Point> tick(Connections const& graph,Frame const& f) {
        Cable const* active=nullptr;
        if(!endpoints && idle<6)++idle;
        if(!f.held || (endpoints && (f.jumpPressed || f.collision))) {
            stop(f.collision);
            return {};
        }
        if(endpoints) {
            for(auto const& link:graph.lines) {
                if(link.first==endpoints->first && link.second==endpoints->second){active=&link;break;}
            }
            if(!active || !(motion.t>=0.f && motion.t<=1.f)){stop();return {};}
        } else {
            if(idle<=5 && (collided || f.jump))return {};
            for(auto const& link:graph.lines) {
                if(!link.shape.canGrab(f.feet,f.height,f.width,f.velocity[1]))continue;
                float t=link.shape.parameter(f.feet);
                if(!(t>=0.f && t<=1.f))return {};
                auto tangent=link.shape.horizontalDirection();
                tangent[1]=link.shape.slope(t);
                motion={t,dot(tangent,f.velocity)/grapple::length(tangent)};
                active=&link;
                endpoints={{link.first,link.second}};
                axis=link.shape.horizontalDirection();
                angle=0;
                break;
            }
            if(!active)return {};
        }
        powered=active->powered;
        Point input=add(scale(f.look,f.forward),scale(Point{f.look[2],0.,-f.look[0]},f.left));
        double len=grapple::length(input);
        if(len>1.e-4)input=scale(input,1./len);else input={};
        slope=active->shape.slope(motion.t);
        auto goal=motion.advance(active->shape,f.look,input,powered,f.fluid,f.gravity,f.speedRatio);
        goal[1]-=1.1*f.height;
        if(!std::isfinite(dot(goal,goal))){stop();return {};}
        double incline=slope;
        double a=motion.acceleration/std::sqrt(1.+incline*incline);
        angle=float(std::lerp(double(angle),std::atan2(-a,f.gravity+a*incline),.1));
        return goal;
    }
    static float volume(Point movement) {
        double squared=dot(movement,movement);
        return squared>=1.e-7?float(std::clamp(.8*squared,0.,1.)):0.f;
    }
};
}
