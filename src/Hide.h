#pragma once
#include "Motion.h"
#include <algorithm>
#include <cmath>
#include <optional>
#include <string_view>

namespace parcool::cover {
struct Cell {
    int x{},y{},z{};
    bool operator==(Cell const&) const = default;
    Cell above() const { return {x,y+1,z}; }
};
struct Point { double x{},y{},z{}; };
// Match both components on the correct simulation side. No entity or
// component pointer in this snapshot is ever dereferenced by the consumer.
struct Binding {
    void const* shape{};
    void const* motion{};
    Point target{};
    bool matches(void const* box,void const* state,Point feet) const noexcept {
        if(!shape || shape!=box || !motion || motion!=state)return false;
        // One travel step can already have applied the normal gravity offset.
        // A teleport or unrelated correction must cancel the exception.
        return std::abs(feet.x-target.x)<.125 && std::abs(feet.y-target.y)<.125 &&
               std::abs(feet.z-target.z)<.125;
    }
};
enum class Phase { Entering, Settled, Returning };
inline Phase phase(int age) noexcept {return age<3?Phase::Entering:Phase::Settled;}
inline bool inReach(Point a, Point b) {
    double dx=a.x-b.x,dy=a.y-b.y,dz=a.z-b.z;
    return dx*dx+dy*dy+dz*dz<1.8*1.8;
}
struct Area {
    Cell low,high;
    Point start,center;
    bool upright;
    float yaw;

    Point position(int age) const {
        if(age>=2)return center;
        float t=float(age+1)/3.f;
        double w=t<.5f?2*t*t:1-2*(1-t)*(1-t);
        return {std::lerp(start.x,center.x,w),std::lerp(start.y,center.y,w),std::lerp(start.z,center.z,w)};
    }
};
// The Java position marker returns to the entry on the first non-hiding tick.
// Retain the client's choice for the integrated host, but never move to a
// destination the host can no longer validate.
enum class Exit { Entry, Roof };
inline void reserveMovement(Input& input) noexcept {
    input.enabled=false;
    input.fastMove=input.forward=input.sprinting=false;
    input.runBlocked=true;
}
inline Point destination(Area const& area,Exit exit) noexcept {
    if(exit==Exit::Entry)return area.start;
    return {area.center.x,area.high.y+1.,area.center.z};
}
template<class Free>
std::optional<Exit> chooseExit(Area const& area,Exit preferred,Free&& free){
    if(free(destination(area,preferred)))return preferred;
    Exit const other=preferred==Exit::Entry?Exit::Roof:Exit::Entry;
    if(free(destination(area,other)))return other;
    return {};
}
// LivingEntity.getVisibilityPercent is passed to the NeoForge event. ParCool
// multiplies that event by 0.1 times its current modifier, not a fixed 0.1.
inline double detectionRange(double range,bool discrete,bool invisible,int armor,bool matchingHead) noexcept {
    double visibility=discrete?.8:1.;
    if(invisible)visibility*=.7*std::max(.1f,float(armor)/4.f);
    if(matchingHead)visibility*=.5;
    visibility*=visibility*.1;
    return std::max(2.,range*visibility);
}
inline bool supported(std::string_view name){
    return name=="minecraft:hay_block" || name=="minecraft:leaves" || name=="minecraft:leaves2" ||
        (name.starts_with("minecraft:") && name.ends_with("_leaves"));
}
// Return the first valid pair before checking range. A closer pair must not
// displace a valid pair in the direction the player is looking.
template<class Read>
std::optional<Area> find(Cell first,Point feet,Point look,double width,double height,Read&& read) {
    std::string_view const type=read(first);
    if(!supported(type))return {};
    auto air=[&](Cell pos){return std::string_view(read(pos))=="minecraft:air";};
    auto free=[&](Cell pos){return read(pos)==type && air(pos.above());};
    Cell last=first;
    if(!air(first.above())){
        last=first.above();
        if(!free(last))return {};
    }else{
        if(height>=2 || width>=1)return {};
        if(height>=1) {
            int const sx=look.x>0?1:-1,sz=look.z>0?1:-1;
            bool zFirst=std::abs(look.z)>std::abs(look.x);
            for(int i=0;i<4;++i){
                bool z=zFirst==(i==0 || i==3);
                int direction=i<2?1:-1;
                Cell p{first.x+(z?0:direction*sx),first.y,first.z+(z?direction*sz:0)};
                if(free(p)){last=p;break;}
            }
            if(last==first){
                --last.y;
                if(std::abs(feet.y-last.y)>=.2 || read(last)!=type)return {};
            }
        }
    }
    using std::min, std::max;
    Cell lo{(min)(first.x,last.x),(min)(first.y,last.y),(min)(first.z,last.z)};
    Cell hi{(max)(first.x,last.x),(max)(first.y,last.y),(max)(first.z,last.z)};
    Point center{.5+.5*(lo.x+hi.x),double(lo.y),.5+.5*(lo.z+hi.z)};
    if(!inReach(feet,center))return {};
    bool upright=height<hi.y-lo.y+1;
    bool z=upright?std::abs(look.z)>=std::abs(look.x):hi.z-lo.z>hi.x-lo.x;
    return Area{lo,hi,feet,center,upright,z?(look.z>0?0.f:180.f):(look.x>0?-90.f:90.f)};
}
struct State {
    StartDelay delay{};
    bool doing{},dived{};
    int age{};
    template<class Check>
    bool tick(bool allowed,bool dive,bool sneak,bool held,bool hurt,bool changed,Check&& tryEnter){
        bool ready=delay.tick(doing);
        if(doing){
            if(age<10)++age;
            doing=allowed && !changed && (!hurt || (dived && age<10)) && (age<6 || held);
        }else if(ready && allowed && (dive || (sneak && held && !hurt)) && tryEnter()){
            doing=true;
            dived=dive;
            age=0;
        }
        return doing;
    }
};
} // namespace parcool::cover
