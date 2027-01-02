#include "../src/Ledge.h"
#include <array>
#include <cstdio>
#include <cstdlib>

using namespace parcool;
namespace {
int checks{};
void check(bool value,int line){
    if(!value){std::printf("Ledge failure at %d\n",line);std::exit(1);}
    ++checks;
}
#define CHECK(...) check((__VA_ARGS__),__LINE__)
using Vec=Ledge::Vector;
using Box=Ledge::Box;
constexpr Box body{{-.3,0,-.3},{.3,1.8,.3}};
constexpr Ledge::Grip contact{{0,1},{{-.3,2.025,0},{.3,2.25,.45}},-.025,true,{}};
struct Test {
    Ledge state{};
    Motion motion{};
    Input in{};
    Ledge::Keys k{true,false,false,false,true,true,true,true,false,0,0,0,.1f};
    int scans{},clearCalls{};
    bool wall{true};
    double roof=20;
    Vec pos{};
    Ledge::Result tick(){
        return state.step(in,motion,k,pos,body,{},[&]()->std::optional<Ledge::Grip>{
            ++scans;
            if(wall)return contact;
            return {};
        },[&](Box const& b){++clearCalls;return b.max[1]<roof;});
    }
    void start(){
        CHECK(!tick().hasTarget && !tick().hasTarget && !scans);
        auto r=tick();
        CHECK(r.hasTarget && state.hanging && state.started && scans==1);
        CHECK(r.target[1]==-.025 && r.target[2]==.2);
    }
};
}
int main(){
    // One extra gravity step at the transition from solid floor to a gap.
    {
        Box wallBox{{-2.,-3.,.3},{2.,2.,1.3}};
        auto probe=[&](double drop, int direction=1){
            Box b=body;
            b.min[1]-=.025+drop; b.max[1]-=.025+drop;
            return LedgeScan::follow(b,{0,direction},contact,
                [&](Box const&){return std::span<Box const>(&wallBox,1);},
                [](Vec const&){return std::optional<float>{.6f};});
        };
        auto grip=probe(.0784);
        CHECK(grip && std::abs(grip->yCollisionDistance-.0784)<1.e-6);
        CHECK(std::abs(grip->handBoundingBox.min[1]+grip->yCollisionDistance-2.)<1.e-6);
        CHECK(!probe(.10) && !probe(.0784,-1));
        wallBox.max[1]=1.99;
        CHECK(!probe(.0784));
        wallBox.max[1]=1.;
        CHECK(!probe(.0784));
    }
    // The same gravity step while the grip turns an outer or inner corner.
    for(bool outer:{true,false}){
        std::array<Box,2> walls=outer
            ? std::array<Box,2>{Box{{-2.,-3.,.3},{-.35,2.,1.3}},Box{{-2.,-3.,.3},{-.35,2.,1.3}}}
            : std::array<Box,2>{Box{{-2.,-3.,.3},{2.,2.,1.3}},Box{{-1.3,-3.,-2.},{-.3,2.,2.}}};
        auto query=[&](Box const&){return std::span<Box const>(walls);};
        auto friction=[](Vec const&){return std::optional<float>{.6f};};
        auto occupied=[&](Box const& b){
            for(auto const& wall:walls){
                bool hit=true;
                for(int i=0;i<3;++i)hit&=b.min[i]<wall.max[i]-1.e-7 && b.max[i]>wall.min[i]+1.e-7;
                if(hit)return true;
            }
            return false;
        };
        Box b=body;
        b.min[1]-=.025; b.max[1]-=.025;
        auto const turn=Wall::adjacent(b,occupied);
        CHECK(turn.x==-1 && turn.z==1 && turn.protrusion==outer);
        CHECK(LedgeScan::scan(b,turn,query,friction).has_value());
        b.min[1]-=.0784; b.max[1]-=.0784;
        CHECK(!LedgeScan::scan(b,turn,query,friction));
        auto const grip=LedgeScan::follow(b,turn,contact,query,friction);
        CHECK(grip && grip->direction.x==-1 && std::abs(grip->yCollisionDistance-.0784)<1.e-6);
        // Around the corner, but never straight to an unrelated or opposite wall.
        auto old=contact;
        old.direction={1,0};
        CHECK(!LedgeScan::follow(b,turn,old,query,friction));
        old.direction={1,-1};
        CHECK(!LedgeScan::follow(b,turn,old,query,friction));
        for(auto& wall:walls)wall.max[1]=1.99;
        CHECK(!LedgeScan::follow(b,turn,contact,query,friction));
    }
    // Run the two state machines in Client.cpp order. Epic ParCool vetoes
    // Climb Up when a permitted Wall Jump can start on the same press.
    for(bool epic:{false,true})for(bool locked:{false,true})for(bool unlocked:{false,true})
    for(int air:{3,4,9})for(float yaw:{-90.f,-46.f,-45.f,0.f,45.f,46.f,90.f}){
        Test f;
        Wall wall;
        SuperSprint sprint;
        f.k.epic=epic;
        f.k.inaction=locked;
        f.k.yaw=yaw;
        auto step=[&](bool pressed){
            wall.step(f.in,f.motion,sprint,pressed,false,unlocked,true,f.state.controlling(),
                      [&](bool){return Wall::Frame{.direction={0,1},.yaw=yaw,.headYaw=yaw};});
            f.k.leftWall=wall.jumped;
            f.k.allowHang=!wall.jumped;
            f.k.jump=pressed;
            return f.tick();
        };
        f.in.onGround=true;
        step(false);
        f.in.onGround=false;
        // The first airborne sample still sees the preceding ground contact.
        for(int tick=0;tick<air;++tick)step(false);
        CHECK(f.state.hanging);
        int const before=f.motion.stamina;
        auto const result=step(true);
        bool const jump=unlocked && air>=4 && std::abs(yaw)>45.f;
        bool const climb=!jump && !(epic && locked);
        CHECK(wall.jumped==jump && !wall.ran);
        CHECK(f.state.climbing()==climb && result.hasTarget==climb);
        CHECK(!f.state.hanging && !result.launch);
        CHECK(f.motion.stamina==before-((jump||climb)?50:0));
        if(jump)CHECK(wall.mirrored==(yaw>0));
        f.k.inaction=false;
        step(true);
        CHECK(!wall.jumped && !f.state.started);
        CHECK(f.motion.stamina==before-((jump||climb)?50:0));
    }
    for(bool epic:{false,true}){
        Test f;
        f.start();
        f.k.epic=epic;
        f.k.inaction=true;
        f.k.jump=true;
        auto before=f.motion.stamina;
        auto grip=f.tick();
        CHECK(grip.hasTarget==!epic);
        CHECK(f.state.climbing()==!epic);
        CHECK(f.motion.stamina==before-(epic?0:50));
        if(epic){
            f.k.inaction=false;
            CHECK(!f.tick().launch && !f.state.climbing());
        }
    }
    Test t;
    t.start();
    CHECK(t.motion.stamina==1997);
    CHECK(t.tick().hasTarget && !t.state.started);
    t.k.jump=true;
    auto r=t.tick();
    CHECK(!t.state.hanging && t.state.started && t.state.climbing());
    CHECK(t.state.exit.type==LedgeExit::Type::Climb && t.state.age==0);
    CHECK(t.motion.stamina==1944 && r.hasTarget && r.target==Vec{});
    t.k.epic=true;
    t.k.inaction=true; // TryToStart only. Do not cancel an accepted climb.
    for(int i=1;i<=10;++i){
        r=t.tick();
        CHECK(r.hasTarget && !r.launch && !r.low);
        CHECK(r.target==t.state.exit.point(i) && !t.state.started);
    }
    CHECK(!t.tick().hasTarget && !t.state.controlling() && t.motion.stamina==1944);
    for(int n=0;n<4;++n){
        Test f;
        f.start();
        f.roof=3.1;
        f.k.jump=true;
        f.k.allowCrawl=(n&1)!=0;
        f.k.epic=(n&2)!=0;
        r=f.tick();
        CHECK(f.state.exit.destination[1]==(f.k.epic?2.:2.025));
        for(int i=1;i<=4;++i)r=f.tick();
        CHECK(r.launch!=f.k.allowCrawl && r.low==f.k.allowCrawl);
        if(r.launch)CHECK(r.velocity[1]>.55 && !f.state.controlling());
        else CHECK(f.state.climbing() && r.hasTarget);
    }
    Test cast;
    cast.start();
    cast.k.jump=cast.k.backward=true;
    r=cast.tick();
    CHECK(r.launch && !r.hasTarget && cast.state.exit.type==LedgeExit::Type::Castaway);
    CHECK(r.velocity==Vec{0,.3,-.15} && cast.motion.stamina==1977);
    for(int i=1;i<=14;++i)CHECK(!cast.tick().launch && cast.state.exit.type==LedgeExit::Type::Castaway);
    cast.tick();
    CHECK(cast.state.exit.type==LedgeExit::Type::None);
    Test floor;
    floor.start();
    floor.in.onGround=true;
    floor.k.jump=floor.k.backward=true;
    CHECK(!floor.tick().launch && !floor.state.controlling() && floor.clearCalls==0);
    Test t2;
    t2.k.jump=true;
    t2.start();
    CHECK(t2.tick().hasTarget && t2.state.hanging);
    t2.k.held=false;
    CHECK(!t2.tick().hasTarget && !t2.state.controlling());
    t2.k.held=true;
    CHECK(!t2.tick().hasTarget && !t2.tick().hasTarget && t2.tick().hasTarget);
    t2.wall=false;
    CHECK(!t2.tick().hasTarget && !t2.state.contact);
    CHECK(!t2.tick().hasTarget && !t2.state.hanging);
    Test disabled;
    disabled.in.enabled=false;
    for(int i=0;i<6;++i)CHECK(!disabled.tick().hasTarget && !disabled.scans);
    disabled.in.enabled=true;
    disabled.in.useStamina=false;
    for(int i=0;i<720;++i)CHECK(disabled.tick().hasTarget && disabled.motion.stamina==2000);
    disabled.in.useStamina=true;
    disabled.motion.stamina=1;
    CHECK(disabled.tick().hasTarget && disabled.motion.exhausted && !disabled.motion.stamina);
    CHECK(!disabled.tick().hasTarget && !disabled.state.hanging);
    // A jump exit paid with the last stamina still lifts the player. A full
    // climb just ends, and neither may move a player who takes flight.
    for(bool jumping:{false,true})for(int left:{1000,53,20})for(bool flying:{false,true}){
        Test last;
        last.start();
        last.motion.stamina=left;
        last.roof=jumping?0:20;
        last.k.jump=true;
        CHECK(last.tick().hasTarget && last.state.climbing());
        CHECK((last.state.exit.type==LedgeExit::Type::Jump)==jumping);
        CHECK(last.motion.exhausted==(left==20));
        last.k.jump=false;
        last.in.flying=flying;
        bool const stopped=flying || last.motion.exhausted;
        auto end=last.tick();
        CHECK(last.state.climbing()==!stopped);
        CHECK(end.launch==(stopped && jumping && !flying));
        if(end.launch)CHECK(end.velocity[1]>.5 && end.velocity[1]<.7);
    }
    Test cancel;
    cancel.start();
    cancel.k.jump=cancel.k.leftWall=true;
    CHECK(!cancel.tick().hasTarget && !cancel.state.controlling() && !cancel.clearCalls);
    Ledge::Keys keys{};
    keys.speed=.1f;
    keys.left=1;
    CHECK(Ledge::gripMove(contact,keys)[0]==double(.1f));
    keys.yaw=180;
    CHECK(Ledge::gripMove(contact,keys)[0]==0.);
    auto grip=contact;
    grip.direction={1,1,false};
    keys.yaw=0;
    Vec side=Ledge::gripMove(grip,keys);
    CHECK(side[0]>0 && side[0]==-side[2]);
    grip.direction.protrusion=true;
    keys.left=-1;
    CHECK(Ledge::gripMove(grip,keys)[0]==0.);
    std::printf("PASS %d ledge action and movement checks\n",checks);
}
