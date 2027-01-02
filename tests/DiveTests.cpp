#include "../src/PoseJumps.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>

using namespace parcool;
using namespace parcool::pose;
static int checks{};
#define CHECK(...) do { ++checks; if (!(__VA_ARGS__)) {std::printf("failed at %d\n",__LINE__); std::exit(1);} } while (0)
static bool near(float x,float y) {return std::abs(x-y)<.000001f;}
static void compare(char const* path) {
    std::ifstream data(path);
    int active,index,continued,rows=0;
    float f,l,first,partial,progress,expected,forward,left;
    double old,speed;
    Dive d{};
    while(data>>active>>index>>f>>l>>old>>speed>>first>>partial>>progress>>continued>>expected>>forward>>left) {
        d.doing=true;
        d.sky=active!=0;
        d.previous=float(old);
        d.current=float(speed);
        float dy=d.previous+partial*(d.current-d.previous);
        CHECK(near(Dive::progress(first,dy),progress));
        CHECK(near(Dive::vertical(d.current),expected));
        auto copy=d;
        copy.step({.onGround=false},{},{.dy=speed,.allowDive=true,.allowSky=true},[](bool){return false;});
        CHECK(copy.doing==bool(continued));
        if (rows%15==0) {
            d.doing=d.sky=true;
            d.previous=d.current=0;
            d.step({.onGround=false},{},{.dy=speed,.forward=f,.left=l,.allowDive=true,.allowSky=true},[](bool){return false;});
        }
        CHECK(near(d.leanForward*.1f,forward) && near(d.leanLeft*.1f,left));
        ++rows;
    }
    CHECK(data.eof() && rows==6300);
    std::printf("%d reference samples matched\n",rows);
}

int main(int argc,char** argv) {
    auto clear=[](bool){return true;};
    auto open=[](obstacle::Box const&){return true;};
    auto air=[](auto,int){return DiveCell::Air;};
    CHECK(diveSpace({0,4,0},.6,1.8,90,false,open,air));
    for(int first=0;first<8;++first) for(int depth=0;depth<6;++depth) for(int y=0;y<2;++y) {
        auto water=[&](auto,int n){return n<first?DiveCell::Air:n<first+depth?DiveCell::Water:DiveCell::Other;};
        auto bottom=[&](obstacle::Box const& b){return b.min[1]>=0.;};
        CHECK(diveSpace({0,2.92,0},.6,1.8,0,y!=0,bottom,water)==(depth>=3 && first<6));
        CHECK(!diveSpace({0,2.89,0},.6,1.8,0,y!=0,bottom,water));
    }
    for (int i=0;i<4;++i) {
        int query=0;
        auto blocked=[&](obstacle::Box const&){return query++!=i;};
        CHECK(!diveSpace({0,9,0},.6,1.8,0,false,blocked,air) && query==i+1);
    }
    Dive d;
    CHECK(d.height.update(10,146)==0);
    CHECK(near(float(d.height.update(11,146.42f)),146.42f-146.f));
    CHECK(d.height.update(12,146.75f)>0);
    CHECK(d.height.update(19,146.797f)==0);
    CHECK(d.height.update(20,146.495f)<-.3);
    d.reset();
    CHECK(d.height.update(21,60)==0);
    Input input{};
    input.onGround=true;
    input.sprinting=true;
    Dive::Frame frame{.allowDive=true,.allowSky=true};
    auto tick=[&]{d.step(input,{},frame,clear);};
    for(int i=0;i<4;++i) tick();
    frame.jump=frame.takeoff=true;
    tick();
    CHECK(!d.doing);
    input.onGround=false;
    frame.dy=.42;
    frame.takeoff=false;
    tick();
    CHECK(d.doing && !d.sky && !d.inAir && near(d.initial,.42f));
    frame.jump=false;
    frame.dy=-.1;
    tick();
    frame.jump=true;
    frame.dy=-.18;
    frame.forward=1;
    frame.left=-1;
    tick();
    CHECK(d.sky && d.leanForward==1 && d.leanLeft==-1);
    frame.left=0;
    for(int i=0;i<12;++i){frame.dy-=.06;tick();}
    CHECK(d.sky && d.leanForward==10);
    frame.jump=false;
    tick();
    frame.jump=true;
    tick();
    CHECK(d.doing && !d.sky);
    input.inFluid=true;
    tick();
    CHECK(!d.doing && d.enteredWater);
    tick();
    CHECK(!d.enteredWater);
    input.inFluid=false;
    input.sprinting=false;
    for(int k=0;k<3;++k){
        d.reset();
        frame.jump=k==0;
        frame.crawl=false;
        frame.dy=-.7;
        for(int i=0;i<6;++i){tick();CHECK(!d.doing);}
        frame.crawl=k!=0;
        frame.allowSky=k!=2;
        tick();
        CHECK(d.doing && d.inAir && d.sky==(k==1));
        input.enabled=false;
        tick();
        CHECK(!d.doing && !d.sky);
        input.enabled=true;
    }
    // Jump again on the first tick after a dive lands.
    d.reset();
    input={};
    input.sprinting=true;
    frame={.allowDive=true};
    auto jump=[&](bool early) {
        input.onGround=early;
        frame.takeoff=true;
        frame.dy=early ? 0. : .42;
        tick();
        input.onGround=frame.takeoff=false;
        frame.dy=.33;
    };
    input.onGround=true;
    for(int i=0;i<4;++i) tick();
    for(bool early : {false,true}) {
        jump(false);
        CHECK(d.doing);
        input.onGround=true;
        frame.dy=-.5;
        tick();
        CHECK(!d.doing);
        jump(early);
        CHECK(!d.doing);
        tick();
        CHECK(!d.doing);
        frame.dy=.25;
        tick();
        CHECK(d.doing && !d.inAir && near(d.initial,.25f));
        input.onGround=true;
        for(int i=0;i<4;++i) tick();
    }
    // A jump without sprint is used up, and one that lands is forgotten.
    input.sprinting=false;
    jump(false);
    input.sprinting=true;
    tick();
    CHECK(!d.doing);
    input.onGround=true;
    tick();
    input.standing=false;
    jump(false);
    input.onGround=true;
    tick();
    input.onGround=false;
    input.standing=true;
    tick();
    CHECK(!d.doing);
    // Seven airborne ticks, counting the first as zero.
    d.reset();
    frame={.dy=-.7,.allowDive=true};
    for(int i=0;i<5;++i) tick();
    frame.crawl=true;
    tick();
    CHECK(!d.doing);
    d.reset();
    frame.crawl=false;
    for(int i=0;i<6;++i) tick();
    frame.crawl=true;
    tick();
    CHECK(d.doing && d.inAir);
    // Skydive cancel, restart and lean. Start one from a long fall.
    auto skydive=[&](double speed){
        d.reset();
        input={};
        frame={.dy=speed,.allowDive=true,.allowSky=true};
        for(int i=0;i<6;++i)tick();
        frame.crawl=true;
        tick();
        frame.crawl=false;
        CHECK(d.doing && d.inAir && d.sky && !d.leanForward && !d.leanLeft);
    };
    auto run=[&](int ticks){while(ticks-->0)tick();};
    // One press cancels and a held key never restarts it. A new press works
    // from the third tick after the cancel, and an early one is not stored.
    for(int gap:{2,3,4}){
        skydive(-1.);
        frame.left=1;
        run(12);
        CHECK(d.leanLeft==10);
        frame.jump=true;
        tick();
        CHECK(d.doing && !d.sky);
        run(gap==4?20:0);
        CHECK(d.doing && !d.sky);
        frame.jump=false;
        run(gap-1);
        frame.jump=true;
        tick();
        CHECK(d.doing && d.sky==(gap!=2));
        if(d.sky)CHECK(d.leanLeft==1 && !d.leanForward); // not the old lean
        run(20);
        CHECK(d.doing && d.sky==(gap!=2));
    }
    // Each side builds to ten, turns without a jump and returns to zero.
    for(int side:{1,-1}){
        skydive(-1.);
        frame.left=float(side);
        for(int i=1;i<=12;++i){tick();CHECK(d.leanLeft==side*(std::min)(i,10) && !d.leanForward);}
        frame.left=float(-side);
        tick();
        CHECK(d.leanLeft==side*9);
        run(19);
        CHECK(d.leanLeft==-side*10);
        frame.left=0;
        for(int i=9;i>=0;--i){tick();CHECK(d.leanLeft==-side*i);}
        run(3);
        CHECK(!d.leanLeft);
        frame.forward=float(-side);
        frame.left=float(side);
        run(4);
        CHECK(d.leanForward==-side*4 && d.leanLeft==side*4);
        frame.forward=0;
        run(2);
        CHECK(d.leanForward==-side*2 && d.leanLeft==side*6);
    }
    // Losing the permission ends Skydive alone. Landing ends both.
    skydive(-1.);
    frame.allowSky=false;
    tick();
    CHECK(d.doing && !d.sky);
    skydive(-1.);
    frame.left=1;
    run(5);
    input.onGround=true;
    tick();
    CHECK(!d.doing && !d.sky);
    // The first slowed tick at full falling speed is the closest to Dive's limit.
    skydive(-3.92f);
    for(int i=0;i<60;++i){
        frame.dy=Dive::vertical(float((float(frame.dy)-.08)*.98));
        tick();
        CHECK(d.doing && d.sky);
    }
    CHECK(frame.dy>-1.8);
    JumpStack stack{};
    render::Jumps event{.diving=true,.airDive=true,.sky=true,.diveInitial=.42f,
                        .divePrevious=-.7f,.diveCurrent=-.8f,.leanLeft=-1.f};
    for(int i=0;i<20;++i) stack.step(false,event,0);
    CHECK(stack.count==2 && stack.tracks[0].action==Jump::AirDive && stack.tracks[1].action==Jump::Sky);
    JumpClips clips{};
    Clip turn{},neutral{};
    for(auto& key:turn)key[LeftArm].translation.x=.35f;
    clips[unsigned(Jump::Sky)]=neutral;
    clips[unsigned(Jump::SkyLeft)]=turn;
    auto const pose=stack.compose({},clips,{});
    CHECK(near(pose.parts[RightArm].translation.x,-.35f) && near(pose.parts[LeftArm].translation.x,0));
    stack.step(false,{.divedIntoWater=true},0);
    CHECK(stack.count==3 && stack.tracks[2].action==Jump::Entry);
    for(int i=0;i<9;++i) stack.step(false,{},0);
    CHECK(stack.count==0);
    if (argc>1) compare(argv[1]);
    std::printf("PASS %d dive checks\n",checks);
}
