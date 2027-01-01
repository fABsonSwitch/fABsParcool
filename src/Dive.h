#pragma once

#include "Motion.h"
#include "Obstacle.h"
#include <algorithm>

namespace parcool {

// Depth is measured below the feet, not below the camera.
enum class DiveCell { Air, Water, Other };

template<class Clear, class Cell>
bool diveSpace(obstacle::Vector pos, double width, double height, double yaw, bool inAir,
               Clear clear, Cell cell) {
    if (!(width>0 && height>0 && std::isfinite(yaw))) return false;
    auto space=[&](double radius, double low) {
        obstacle::Box box{{pos[0]-radius,pos[1]+low,pos[2]-radius},
                          {pos[0]+radius,pos[1]+height*1.5,pos[2]+radius}};
        return box.valid() && clear(box);
    };
    if (!inAir) {
        auto const origin=pos;
        auto const direction=obstacle::horizontal(yaw,1.);
        for (int i=0;i<4;++i) {
            for (int axis : {0,2}) pos[axis]=origin[axis]+direction[axis]*width*1.5*i;
            if (!space(width*1.5,.05)) return false;
        }
        for (int axis : {0,2}) pos[axis]=origin[axis]+direction[axis]*4.;
    }
    if (space(width*2.,-7.)) return true;
    for (int i=0;i<6;++i) {
        auto const material=cell(pos,i);
        if (material==DiveCell::Air) continue;
        return material==DiveCell::Water && cell(pos,i+1)==DiveCell::Water &&
               cell(pos,i+2)==DiveCell::Water && space(width*2.,-2.9);
    }
    return false;
}

struct Dive {
    // The integrated Bedrock client has already copied current position to
    // mPosPrev by the end of normalTick. Keep consecutive foot samples.
    struct Height {
        bool valid{};
        unsigned tick{};
        float feet{};
        double update(unsigned now,float y) noexcept {
            double const dy=valid && now-tick==1u ? double(y)-feet : 0.;
            valid=std::isfinite(y);
            tick=now;
            feet=y;
            return valid ? dy : 0.;
        }
    } height{};
    struct Frame {
        double dy{};
        float forward{}, left{};
        bool jump{}, crawl{}, takeoff{}, longJump{};
        bool allowDive{}, allowSky{};
    };
    bool doing{}, inAir{}, sky{}, enteredWater{};
    float initial{}, previous{}, current{};
    int leanForward{}, leanLeft{};

    static float progress(float initialY, float dy) noexcept {
        if (!(initialY>0.f)) return 1.f;
        return float((std::max)(0.,2./(1.+std::exp(double(dy/initialY)-1.))-.9621171572600098));
    }
    static float vertical(float vy) noexcept { return float(double(vy)*.97); }
    void reset() noexcept { *this={}; }

    template<class Space>
    void step(Input const& input, Motion const& motion, Frame frame, Space clear) {
        enteredWater=false;
        auto const ready=delay.tick(doing);
        auto const skyReady=skyDelay.tick(sky);
        bool const jumpEdge=frame.jump && held<0;
        bool const crawlEdge=frame.crawl && !wasCrawling;
        wasCrawling=frame.crawl;
        held=frame.jump ? (std::min)(6,held+1) : -1;
        airborne=input.onGround ? -1 : (std::min)(6,airborne+1);
        sinceLong=frame.longJump ? 0 : (std::min)(2,sinceLong+1);
        // Bedrock can report takeoff while still grounded. Defer the event
        // until position actually changes, without treating a held key as another jump.
        // Java also keeps it until the action can start, so a jump straight after
        // a dive still counts. Forget it on landing.
        if (frame.takeoff) jumpEvent=true;
        else if (input.onGround) jumpEvent=false;
        bool const pending=frame.takeoff && (input.onGround || frame.dy<=0);
        bool const valid=input.enabled && !input.flying && !input.fallFlying && !input.spectator &&
                         !input.inFluid && input.standing && !motion.exhausted && frame.allowDive;
        if (!input.enabled) jumpEvent=false;
        bool const wasDiving=doing;
        bool requestSky=false;
        if (doing) {
            doing=valid && !input.onGround && current<=previous*(sky?.97f:1.f)+.0001f;
            if (doing) {
                previous=current;
                current=float(frame.dy);
            }
        } else if (ready && valid && !input.onGround) {
            bool const launch=jumpEvent && !pending;
            bool const falling=!jumpEvent && airborne>5 && double(frame.dy)<=-.7 &&
                               (held>5 || crawlEdge);
            if (launch) jumpEvent=false;
            if (((launch && input.sprinting && sinceLong>=2) || falling) && clear(falling)) {
                doing=true;
                inAir=falling;
                previous=current=float(frame.dy);
                initial=inAir ? .42f : current;
                requestSky=inAir && crawlEdge;
            }
        }
        enteredWater=wasDiving && !doing && input.inFluid && input.enabled && frame.allowDive;
        if (!doing || !frame.allowSky) sky=false;
        else if (sky) {
            if (jumpEdge) sky=false;
        } else if (skyReady && (requestSky || (frame.dy<0 && jumpEdge))) {
            sky=true;
            leanForward=leanLeft=0;
        }
        // The working tick already runs on the tick that starts the action.
        if (sky) {
            lean(leanForward,frame.forward);
            lean(leanLeft,frame.left);
        }
    }
private:
    StartDelay delay{},skyDelay{};
    bool wasCrawling{},jumpEvent{};
    int airborne{-1},held{-1},sinceLong{2};
    static void lean(int& axis,float impulse) noexcept {
        if (double(impulse)>.0001) axis=(std::min)(10,axis+1);
        else if (double(impulse)<-.0001) axis=(std::max)(-10,axis-1);
        else axis+=(axis<0)-(axis>0);
    }
};
} // namespace parcool
