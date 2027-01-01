#include "../src/Ledge.h"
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
