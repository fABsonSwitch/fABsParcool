#pragma once
#include "Motion.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <numeric>
#include <optional>
#include <string_view>
#include <utility>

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
// Borrow only the solid-breathing flag, never the water or lava flags.
struct CoverAir {
    bool changed{};
    bool update(bool current,bool hiding) noexcept {
        if(!hiding)return std::exchange(changed,false)?false:current;
        if(!current)changed=true;
        return true;
    }
};
// A block ejection is 0.1 blocks/tick on the horizontal plane, even if
// the old packet replayed on only one axis. Preserve actual lateral steps.
inline bool ejectionSpeed(Point velocity) noexcept {
    return std::abs(velocity.x*velocity.x+velocity.z*velocity.z-.01)<.00001;
}
// Bedrock can replay the covered axis and discard the previous tick's
// velocity on the other axis. Repair only a measured loss of momentum.
struct Stride {
    double distance{}, speed{};
    struct Result { double distance, speed; };
    std::optional<Result> resume(double observed,double intended) const noexcept {
        if(!(std::abs(distance)>.005 && std::abs(intended)<=.35 &&
             std::abs(observed+speed-intended)<.001 && observed*intended>0 &&
             std::abs(speed)>.002))return {};
        auto const drag=speed/distance;
        if(!(drag>0 && drag<=1))return {};
        return Result{intended,intended*drag};
    }
};
inline bool idleEjection(Point previous,Point recovered,Point velocity) noexcept {
    return std::abs(previous.x-recovered.x)<.0005 &&
           std::abs(previous.z-recovered.z)<.0005 &&
           ejectionSpeed(velocity);
}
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
inline Point destination(Area const& area,Exit exit) noexcept {
    if(exit==Exit::Entry)return area.start;
    return {area.center.x,area.high.y+1.,area.center.z};
}
// Snapshot the one-block shell once per simulation tick. The render hook
// has no world reads, even while a chunk is being unloaded.
template<class Solid>
std::uint64_t coverNeighbors(Cell lo,Cell hi,Solid&& solid){
    if(hi.x<lo.x || hi.y<lo.y || hi.z<lo.z ||
       (hi.x-lo.x)+(hi.y-lo.y)+(hi.z-lo.z)>1)return ~std::uint64_t{};
    std::uint64_t mask{};
    for(int z=-1;z<=hi.z-lo.z+1;++z)
        for(int y=-1;y<=hi.y-lo.y+1;++y)
            for(int x=-1;x<=hi.x-lo.x+1;++x){
                Cell c{lo.x+x,lo.y+y,lo.z+z};
                if(c!=lo && c!=hi && solid(c))
                    mask|=std::uint64_t{1}<<((x+1)+4*(y+1)+16*(z+1));
            }
    return mask;
}
inline bool clearPivot(Cell lo,Cell hi,Point eye,Point end,std::uint64_t solids) noexcept {
    // Sweep a small box along the camera shift. Test the segment against
    // expanded blocks so a diagonal move can't slip past a touching corner.
    constexpr double r=.10;
    double const a[]{eye.x-lo.x+1,eye.y-lo.y+1,eye.z-lo.z+1};
    double const b[]{end.x-lo.x+1,end.y-lo.y+1,end.z-lo.z+1};
    int const limits[]{hi.x-lo.x+3,hi.y-lo.y+3,hi.z-lo.z+3};
    for(int i=0;i<3;++i){
        if(!(a[i]>r && b[i]>r && a[i]<limits[i]-r && b[i]<limits[i]-r))return false;
    }
    while(solids){
        auto const bit=std::countr_zero(solids);
        solids&=solids-1;
        int const cell[]{bit&3,(bit>>2)&3,bit>>4};
        double first=0.,last=1.;
        for(int i=0;i<3;++i){
            double lower=cell[i]-r,upper=cell[i]+1.+r;
            double const delta=b[i]-a[i];
            if(delta==0.){
                if(a[i]<lower || a[i]>upper){ first=2.; break; }
                continue;
            }
            if(delta<0)std::swap(lower,upper);
            first=(std::max)(first,(lower-a[i])/delta);
            last=(std::min)(last,(upper-a[i])/delta);
            if(first>last)break;
        }
        if(first<=last)return false;
    }
    return true;
}
// Move an embedded third-person pivot up to the near face of just the
// occupied blocks. Bedrock still checks the path beyond that face.
inline double cameraShift(Cell lo,Cell hi,Point eye,Point forward) noexcept {
    double gap=4.;
    auto axis=[&](int l,int h,double pos,double dir){
        if(!std::isfinite(pos)||!std::isfinite(dir)||pos<l-.12||pos>h+1.12)return false;
        if(dir>.00001)gap=(std::min)(gap,(pos-l+.12)/dir);
        if(dir<-.00001)gap=(std::min)(gap,(h+1.12-pos)/-dir);
        return true;
    };
    return axis(lo.x,hi.x,eye.x,forward.x) && axis(lo.y,hi.y,eye.y,forward.y) &&
           axis(lo.z,hi.z,eye.z,forward.z) && gap>0. && gap<2.5 ? gap : 0.;
}
// Actor::_setPos changes the position, but Bedrock's next movement pass
// reconstructs it from the collision box. Translate without resizing it.
inline Point boxShift(Point low,Point high,Point dest) noexcept {
    return {dest.x-std::midpoint(low.x,high.x),dest.y-low.y,dest.z-std::midpoint(low.z,high.z)};
}
// One old host sample can arrive after the release tick, on one axis or all of
// them, while the player already walks away. Compare consecutive local samples
// so live movement on the other axes survives the correction.
struct ExitWatch {
    static constexpr unsigned window=4;
    struct Recovery { Point target{},previous{}; };
    unsigned remaining{};
    bool live{};
    Exit preferred{};
    Point last{};
    int hurt{};

    void arm(std::optional<Exit> exit,Point at={},int hurtTime=0) noexcept {
        live=exit.has_value();
        remaining=live ? window : 0u;
        last=at;
        hurt=hurtTime;
        if(exit)preferred=*exit;
    }
    void cancel() noexcept { live=false; remaining=0; }
    // The host can leave cover later than the client. Give its own exit the
    // same four ticks, unless a hit or teleport already ended the watch.
    void renew() noexcept { if(live)remaining=window; }
    void placed(Point at) noexcept { last=at; }

    // Call once per local tick after the original movement. The result still
    // needs a collision check. Velocity belongs to the caller and is unchanged.
    std::optional<Recovery> observe(Area const& area,Point now,Point velocity,int hurtTime) noexcept {
        if(!live)return {};
        Point const before=std::exchange(last,now);
        bool const hit=hurtTime>std::exchange(hurt,hurtTime);
        double const from[]{before.x,before.y,before.z},to[]{now.x,now.y,now.z};
        double const center[]{area.center.x,area.center.y,area.center.z};
        // When the old sample lands exactly on the cover centre, Bedrock's
        // ejection impulse can look like a short walk on one axis. Keep the
        // normal velocity test on partial replays and genuine lateral steps.
        bool const pushed=ejectionSpeed(velocity) && std::abs(now.x-area.center.x)<.005 &&
                          std::abs(now.z-area.center.z)<.005;
        double const speed[]{pushed?0.:velocity.x,velocity.y,pushed?0.:velocity.z};
        bool replayed[3]{},far=false;
        for(int i=0;i<3;++i){
            double const step=to[i]-from[i];
            if(hit || !(std::abs(step)<=2.5)){ cancel(); return {}; }
            // Walking leaves about half of each step as velocity. A replayed
            // coordinate moves without any matching velocity.
            bool const ordinary=step*speed[i]>0 && std::abs(speed[i])>=.25*std::abs(step);
            replayed[i]=std::abs(to[i]-center[i])<.005 && !ordinary;
            far=far || (!replayed[i] && std::abs(step)>.75);
        }
        // More than a normal step on a live axis is a teleport.
        if(far){ cancel(); return {}; }
        auto jumped=[&](int i,double least){return replayed[i] && std::abs(to[i]-from[i])>least;};
        // Landing also stops Y at a block top. Only a whole block of drop
        // from the roof can be a replay by itself.
        bool const rewound=jumped(0,.125) || jumped(2,.125) || (preferred==Exit::Roof && jumped(1,.9));
        if(!remaining)return {};
        --remaining;
        if(!rewound)return {};
        remaining=0;
        return Recovery{{replayed[0]?before.x:now.x,replayed[1]?before.y:now.y,replayed[2]?before.z:now.z},before};
    }
};
// A late host may already have accepted the client's exit and later steps.
// Only move it while it still stands at its own anchor or inside the blocks.
inline bool stillCovered(Area const& area,std::optional<Point> anchor,Point feet) noexcept {
    if(anchor && std::abs(feet.x-anchor->x)<.125 && std::abs(feet.y-anchor->y)<.125 &&
       std::abs(feet.z-anchor->z)<.125)return true;
    return feet.x>area.low.x && feet.x<area.high.x+1. && feet.z>area.low.z && feet.z<area.high.z+1. &&
           feet.y>area.low.y-.125 && feet.y<area.high.y+1.-.01;
}
// The host can run the client's first step out of cover inside its own travel,
// before it handles the exit. Putting it back on the exit point then loses
// that step for good. Return the point where the step ends. Each horizontal
// axis must still be at the anchor or exactly where the client's step landed.
inline std::optional<Point> firstStep(Point held,Point now,Point exit,Point travel) noexcept {
    if(travel.y>0 || !(std::abs(now.y-held.y)<.125))return {};
    bool taken=false;
    auto axis=[&](double from,double at,double start,double step){
        if(!(std::abs(step)<=.35))return false;
        bool const same=std::abs(at-from)<.002;
        bool const moved=std::abs(step)>.005 && std::abs(at-start-step)<.002;
        taken=taken || (moved && !same);
        return same || moved;
    };
    if(!axis(held.x,now.x,exit.x,travel.x) || !axis(held.z,now.z,exit.z,travel.z) || !taken)return {};
    return Point{exit.x+travel.x,exit.y,exit.z+travel.z};
}
inline void reserveMovement(Input& input) noexcept {
    input.enabled=false;
    input.fastMove=input.forward=input.sprinting=false;
    input.runBlocked=true;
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
