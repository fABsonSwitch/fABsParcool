#include "../src/Hide.h"
#include "../src/Dodge.h"
#include "../src/PoseJumps.h"
#include "../build/pose/PoseData.h"
#include <cstdio>
#include <cstdlib>
using namespace parcool::cover;
static int checks;
#define CHECK(...) do { if(!(__VA_ARGS__)){std::printf("failure line %d\n",__LINE__);std::exit(1);}++checks;}while(false)
int main(){
    // Range is floored after applying the NeoForge event's multiplier.
    CHECK(detectionRange(16,false,false,0,false)==2.);
    CHECK(detectionRange(32,false,false,0,false)==3.2);
    CHECK(std::abs(detectionRange(64,false,true,4,false)-3.136)<1.e-6);
    CHECK(detectionRange(64,false,true,2,false)==2.);
    CHECK(detectionRange(64,false,false,4,true)==2.);
    CHECK(std::abs(detectionRange(128,false,false,0,true)-3.2)<1.e-6);
    CHECK(std::abs(detectionRange(128,true,false,0,false)-8.192)<1.e-6);
    for(bool tall:{false,true}){
        Area const area{{-2,64,8},{tall?-2:-1,tall?65:64,8},
                        {-1.5,64,7.6},{tall?-1.5:-1.,64,8.5},tall,0};
        for(int local=0;local<4;++local)for(int host=0;host<4;++host){
            auto permitted=[&](Point p,int mask){
                if(p.y==64){
                    CHECK(p.x==area.start.x && p.z==area.start.z);
                    return (mask&1)!=0;
                }
                CHECK(p.y==(tall?66:65) && p.x==area.center.x && p.z==area.center.z);
                return (mask&2)!=0;
            };
            auto chosen=chooseExit(area,Exit::Entry,[&](Point p){return permitted(p,local);});
            CHECK(bool(chosen)==(local!=0));
            if(!chosen)continue;
            CHECK(*chosen==((local&1)?Exit::Entry:Exit::Roof));
            auto confirmed=chooseExit(area,*chosen,[&](Point p){return permitted(p,host);});
            CHECK(bool(confirmed)==(host!=0));
            if(confirmed)CHECK(*confirmed==(host==3?*chosen:host==1?Exit::Entry:Exit::Roof));
        }
    }
    // A latched dodge otherwise keeps moving for up to 12 ticks after key-up.
    for(int age=0;age<parcool::Dodge::duration;++age){
        parcool::Dodge dodge;
        parcool::Input in;
        parcool::Motion motion;
        in.onGround=true;
        auto tick=[&](bool held){dodge.step(in,motion,held,1,0,0,.1f);};
        for(int i=0;i<3;++i)tick(false);
        tick(true);
        for(int i=0;i<age;++i)tick(false);
        CHECK(dodge.doing);
        int const before=motion.stamina;
        in.fastMove=in.forward=in.sprinting=true;
        reserveMovement(in);
        tick(false);
        motion.stepLocomotion(in);
        CHECK(!dodge.doing && !dodge.protects(false) && dodge.x==0 && dodge.z==0);
        CHECK(!in.enabled && !motion.running && motion.stamina==before);
    }
    // A dive landing cannot be retried. The very tick that clears exhaustion
    // must see the new value even though locomotion is evaluated later.
    for(bool worn:{false,true})for(bool boots:{false,true})for(bool ground:{false,true})
    for(int mode:{0,1,2}) {
        parcool::Motion m;
        parcool::Input in;
        in.onGround=ground;
        m.equipment(worn,boots);
        m.consume(in,m.staminaLimit);
        CHECK(m.exhausted && m.stamina==0);
        State action;
        for(int t=0;t<3;++t){
            m.step(in);
            CHECK(!action.tick(!m.exhausted,false,false,false,false,false,[]{return true;}));
        }
        if(mode==0){
            int gain=ground?10:4;
            int fullTick=29+m.staminaLimit/gain;
            for(int t=4;t<=fullTick;++t){
                m.beginTick(in);
                CHECK(m.exhausted && m.stamina==(t<30?0:(t-29)*gain));
                m.stepLocomotion(in);
            }
            CHECK(m.stamina==m.staminaLimit);
        }else if(mode==1)in.useStamina=false;
        else in.infinite=true;
        m.beginTick(in);
        CHECK(!m.exhausted && m.stamina==(mode==2?50:m.staminaLimit));
        CHECK(action.tick(!m.exhausted,true,false,false,false,false,[]{return true;}));
        int before=m.stamina;
        m.stepLocomotion(in);
        CHECK(m.stamina==before);
    }
    int clientShape{},clientMotion{},hostShape{},hostMotion{};
    for(auto const centerPoint:{Point{612.5,146,-3517.5},Point{614,146,-3516.5}}){
        Area sample{{},{},{612.5,146,-3516.4},centerPoint,true,0};
        for(int age=0;age<35;++age){
            auto pos=sample.position(age);
            CHECK(phase(age)==(age<3?Phase::Entering:Phase::Settled));
            Binding current{&clientShape,&clientMotion,pos};
            Point rounded{float(pos.x),float(pos.y),float(pos.z)};
            CHECK(current.matches(&clientShape,&clientMotion,rounded));
            CHECK(!current.matches(&hostShape,&clientMotion,rounded));
            CHECK(!current.matches(&clientShape,&hostMotion,rounded));
            CHECK(!current.matches(&hostShape,&hostMotion,rounded));
            rounded.y-=.078;
            CHECK(current.matches(&clientShape,&clientMotion,rounded));
            rounded.x+=.25;
            CHECK(!current.matches(&clientShape,&clientMotion,rounded));
            CHECK(!current.matches(&clientShape,&clientMotion,sample.start));
            CHECK(!current.matches(&clientShape,&clientMotion,{pos.x,NAN,pos.z}));
            current={};
            CHECK(!current.matches(&clientShape,&clientMotion,pos));
            CHECK(!current.matches(nullptr,nullptr,{}));
        }
    }
    constexpr auto hay="minecraft:hay_block";
    constexpr auto air="minecraft:air";
    constexpr auto oak="minecraft:oak_leaves";
    constexpr Cell center{0,0,0};
    constexpr Point feet{.5,0,.5};
    CHECK(supported(oak) && supported(hay) && !supported(air) && !supported("minecraft:stone"));
    CHECK(!supported("acme:fake_leaves"));
    for(int x:{-1,1})for(int z:{-1,1})for(int axis:{0,1})for(int mask=0;mask<16;++mask){
        Cell sorted[4]{{x,0,0},{0,0,z},{0,0,-z},{-x,0,0}};
        if(axis){std::swap(sorted[0],sorted[1]);std::swap(sorted[2],sorted[3]);}
        auto r=find(center,feet,{x*(axis?.5:1.),0,z*(axis?1.:.5)},.6,1.8,[&](Cell c){
            if(c==center)return oak;
            for(int i=0;i<4;++i)if(c==sorted[i])return mask&(1<<i)?oak:hay;
            return air;
        });
        CHECK(bool(r)==(mask!=0));
        if(!r)continue;
        int i=0;
        while(!(mask&(1<<i)))++i;
        CHECK(!r->upright && (r->low==sorted[i] || r->high==sorted[i]));
        CHECK(r->yaw==(sorted[i].x?(x>0?-90.f:90.f):(z>0?0.f:180.f)));
    }
    auto tall=[](Cell c){return c==center || c==center.above()?hay:air;};
    auto r=find(center,{.5,0,-.5},{1.,0,1.},.6,1.5,tall);
    CHECK(r && r->upright && r->yaw==0 && r->center.z==.5);
    CHECK(std::abs(r->position(0).z+.5-2./9)<1.e-6);
    CHECK(std::abs(r->position(1).z+.5-7./9)<1.e-6);
    CHECK(r->position(2).z==.5);
    CHECK(!find(center,{.5,0,-1.3},{},.6,1.5,tall));
    CHECK(find(center,{.5,0,-1.299},{},.6,1.5,tall));
    CHECK(find(center.above(),feet,{},.6,1.5,tall));
    CHECK(!find(center.above(),{.5,.21,.5},{},.6,1.5,tall));
    CHECK(!find(center,feet,{},.6,1.5,[](Cell){return hay;}));
    CHECK(!find(center,feet,{},.6,1.5,[](Cell c){return c==center?oak:c.y==1?hay:air;}));
    for(bool diving:{false,true})for(int stop:{0,1,5,6,7,9,10,11}){
        State s;
        int calls=0;
        auto enter=[&]{++calls;return true;};
        for(int i=0;i<3;++i)CHECK(!s.tick(true,false,false,true,false,false,enter));
        CHECK(s.tick(true,diving,!diving,!diving,diving,false,enter) && calls==1);
        for(int t=1;t<=12;++t){
            bool active=s.tick(true,false,false,true,t>=stop,false,enter);
            CHECK(active==(t<stop || (diving && t<10)));
            if(!active)break;
        }
        CHECK(calls==1);
    }
    State s;
    for(int i=0;i<3;++i)s.tick(true,false,true,true,false,false,[]{return true;});
    CHECK(s.doing);
    for(int i=1;i<=6;++i)CHECK(s.tick(true,false,false,false,false,false,[]{return true;})==(i<6));
    for(int i=0;i<3;++i)CHECK(s.tick(true,false,true,true,false,false,[]{return true;})==(i==2));
    CHECK(!s.tick(true,false,true,true,false,true,[]{return true;}));
    using namespace parcool::pose;
    JumpClips clips{};
    clips[unsigned(Jump::HideLow)]=data::hide_in_block_crawl;
    for(bool upright:{false,true}){
        parcool::render::Jumps j{};
        JumpStack stack{};
        j.hiding=true;
        j.hideYaw=90;
        j.hideStanding=upright;
        for(int i=0;i<45;++i){
            stack.step(true,j,0);
            CHECK(stack.count==1);
            auto sample=stack.compose({},clips,View{.5f});
            if(i>=4)CHECK(sample.blend==1);
            CHECK(std::isfinite(sample.parts[Body].rotation.y));
            CHECK(upright==(sample.parts[Body].translation.y==0.f));
        }
        j.hiding=false;
        for(int i=0;i<5;++i)stack.step(true,j,0);
        CHECK(!stack.count);
    }
    std::printf("PASS %d cover checks\n",checks);
}
