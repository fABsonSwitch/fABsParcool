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
    {
        // From strafeP.log. The host accepted the client's first step on X
        // while still in the hay, so its exit must not take that step back.
        Point const held{612.5,146,-3517.5},now{612.558,146,-3517.5};
        Point const exit{612.656,146,-3516.244},travel{-.098,-.0784,0};
        auto const step=firstStep(held,now,exit,travel);
        CHECK(step && std::abs(step->x-612.558)<1e-9 && step->y==exit.y && step->z==exit.z);
        CHECK(!firstStep(held,held,exit,travel)); // Not accepted yet, so it still runs later.
        CHECK(!firstStep(held,now,exit,{}));      // The client did not move.
        CHECK(!firstStep(held,{612.4,146,-3517.5},exit,travel)); // A push to somewhere else.
    }
    {
        Stride const previous{-.098,-.053508};
        auto const next=previous.resume(-.098,-.151508);
        CHECK(next && std::abs(next->speed+.082723368)<.00001);
        CHECK(next->distance==-.151508);
        CHECK(!previous.resume(-.151508,-.151508));
        CHECK(!previous.resume(.098,-.151508));
        CHECK(!previous.resume(0.,-.053508));
        CHECK(!Stride{}.resume(0.,0.));
        CHECK(!Stride{.005,.1}.resume(.098,.198));
        CHECK(!Stride{.098,-.053508}.resume(-.098,-.151508));
    }
    {
        CoverAir air;
        CHECK(!air.update(false,false));
        CHECK(air.update(false,true));
        for(int i=0;i<360;++i)CHECK(air.update(true,true) && air.changed);
        CHECK(!air.update(true,false));
        CHECK(air.update(true,true) && !air.changed);
        CHECK(air.update(true,false));
        CHECK(idleEjection({},{},{.07071,-.0784,.07071}));
        CHECK(!idleEjection({},{.04,0,0},{.1,0,0}));
        CHECK(!idleEjection({},{},{.06,0,0}));
        Area side{{612,146,-3518},{612,147,-3518},{612.3,146,-3516.369},{612.5,146,-3517.5},true,180};
        for (double offset:{-.2,-.07,.07,.2}) {
            side.start.x=side.center.x+offset;
            ExitWatch check;
            check.arm(Exit::Entry,side.start);
            Point const push{-std::copysign(.07071,offset),-.0784,.07071};
            auto const recovered=check.observe(side,side.center,push,0);
            CHECK(recovered && recovered->target.x==side.start.x &&
                  recovered->target.z==side.start.z && idleEjection(recovered->previous,recovered->target,push));
            check.arm(Exit::Entry,side.start);
            auto const step=check.observe(side,{side.start.x+.1,146,side.center.z},{.1,0,0},0);
            CHECK(step && step->target.x==side.start.x+.1 && step->target.z==side.start.z);
        }
    }
    {
        Area area{{612,146,-3518},{612,147,-3518},{612.567,146,-3516.369},
                  {612.5,146,-3517.5},true,180};
        auto same=[](Point p,Point q){return p.x==q.x && p.y==q.y && p.z==q.z;};
        Point const idle{0,-.078,0},strafe{.1,-.078,0};
        ExitWatch watch;
        auto arm=[&](Exit exit=Exit::Entry,int hurt=0){watch.arm(exit,destination(area,exit),hurt);};
        // Reported trace. X keeps the strafe and only Z returns.
        arm();
        auto fix=watch.observe(area,{612.667,146,-3517.5},strafe,0);
        CHECK(fix && same(fix->target,{612.667,146,-3516.369}) && same(fix->previous,area.start));
        CHECK(!watch.observe(area,{612.767,146,-3517.5},strafe,0)); // Once per exit.
        // Both axes, X alone with a diagonal exit, and any tick of the window.
        for(int tick=0;tick<6;++tick)for(int axes:{1,2,3}){
            Area wide=area;
            wide.start.x=613.4;
            watch.arm(Exit::Entry,wide.start);
            Point at=wide.start;
            for(int i=0;i<tick;++i){
                if(axes==2)at.x+=.1;
                CHECK(!watch.observe(wide,at,axes==2?strafe:idle,0));
            }
            Point bad=at;
            if(axes==2)bad.x+=.1;
            Point want=bad;
            if(axes&1)bad.x=wide.center.x;
            if(axes&2)bad.z=wide.center.z;
            fix=watch.observe(wide,bad,axes==2?strafe:idle,0);
            CHECK(bool(fix)==(tick<4));
            if(fix)CHECK(same(fix->target,want));
        }
        // A small offset on the second axis is restored with the large one.
        arm();
        fix=watch.observe(area,area.center,idle,0);
        CHECK(fix && same(fix->target,area.start));
        arm();
        CHECK(!watch.observe(area,{612.5,146,-3516.369},idle,0));
        // Roof exit shares X and Z with the center, so only Y can rewind.
        arm(Exit::Roof);
        fix=watch.observe(area,{612.6,146,-3517.5},strafe,0);
        CHECK(fix && same(fix->target,{612.6,148,-3517.5}));
        arm();
        watch.last.y=146.4; // Landing beside the cover is not a replay.
        CHECK(!watch.observe(area,area.start,idle,0) && watch.live);
        // A new hit cancels. The old hit that ended cover does not.
        arm();
        CHECK(!watch.observe(area,{612.667,146,-3517.5},strafe,10) && !watch.live);
        arm(Exit::Entry,10);
        CHECK(!watch.observe(area,area.start,idle,9));
        CHECK(watch.observe(area,{612.667,146,-3517.5},strafe,8));
        arm(Exit::Entry,4);
        CHECK(!watch.observe(area,area.start,idle,10) && !watch.live);
        // Teleports, also onto a shared block center, cancel the watch.
        for(Point to:{Point{612.5,146,-3500.5},Point{640.5,146,-3517.5},Point{612.5,180,-3517.5},
                      Point{613.6,146,-3517.5},Point{NAN,146,-3517.5}}){
            arm();
            CHECK(!watch.observe(area,to,idle,0) && !watch.live);
            watch.renew();
            CHECK(!watch.remaining);
        }
        // Walking, sprinting or Fast Run across a center line keeps its speed.
        for(double step:{.13,.2158,.2806,.3367})for(int sign:{-1,1}){
            Area open=area;
            open.start.z=open.center.z-sign*step;
            watch.arm(Exit::Entry,open.start);
            CHECK(!watch.observe(open,open.center,{0,-.078,sign*step*.546},0) && watch.live);
        }
        // Holding back toward the cover does not explain a full replay.
        arm();
        CHECK(watch.observe(area,{612.567,146,-3517.5},{0,-.078,-.118},0));
        // A late host gets its own four ticks. Tracking continues until then.
        arm();
        Point at=area.start;
        for(int i=0;i<9;++i){at.x+=.1;CHECK(!watch.observe(area,at,strafe,0));}
        CHECK(!watch.remaining && watch.live);
        watch.renew();
        fix=watch.observe(area,{at.x+.1,146,-3517.5},strafe,0);
        CHECK(fix && same(fix->target,{at.x+.1,146,-3516.369}));
        watch.arm({});
        watch.renew();
        CHECK(!watch.observe(area,area.center,idle,0) && !watch.remaining);
        // Host ownership at the anchor, inside the pair and after moving out.
        CHECK(stillCovered(area,area.center,area.center));
        CHECK(stillCovered(area,area.position(0),area.position(0)));
        CHECK(stillCovered(area,{},{612.3,146,-3517.2}));
        CHECK(!stillCovered(area,area.center,area.start));
        CHECK(!stillCovered(area,area.center,{612.867,146,-3516.369}));
        CHECK(!stillCovered(area,area.center,destination(area,Exit::Roof)));
        CHECK(!stillCovered(area,{},{NAN,146,-3517.5}));
        auto shift=[&](Point eye,Point dir){return cameraShift(area.low,area.high,eye,dir);};
        CHECK(shift(area.start,{0,0,-1})==0.);
        CHECK(shift(area.center,{0,0,0})==0.);
        CHECK(shift(area.center,{NAN,0,1})==0.);
        Point const eye{612.5,147.62,-3517.5},end{612.5,147.62,-3516.88};
        auto clear=[&](Point to,Cell wall){
            auto mask=coverNeighbors(area.low,area.high,[&](Cell c){return c==area.low||c==area.high||c==wall;});
            return clearPivot(area.low,area.high,eye,to,mask);
        };
        CHECK(clear(end,{612,145,-3518}));
        CHECK(!clear(end,{612,147,-3517}));
        CHECK(!clear({613.1,147.62,-3516.9},{613,147,-3517}));
        CHECK(clear({612.5,148.12,-3517.5},{612,147,-3517}));
        CHECK(!clear({612.5,147.62,-3514.},{612,147,-3517}));
        CHECK(!clear({612.5,147.62,NAN},{}));
        for(int i=0;i<360;++i){
            auto a=i*3.14159265/180;
            Point dir{std::cos(a),0.,std::sin(a)};
            double d=shift({612.5,147.62,-3517.5},dir);
            CHECK(d>=.619 && d<.878);
            CHECK(std::abs(std::max(std::abs(dir.x),std::abs(dir.z))*d-.62)<1.e-6);
        }
    }
    for(bool tall:{false,true}){
        Area area{{612,146,-3518},{612,147,-3518},{612.5,146,-3516.4},
                  tall?Point{612.5,146,-3517.5}:Point{614,146,-3516.5},tall,180};
        auto pos=area.start;
        for(Point target:{area.position(0),area.position(1),area.center,area.center,
                          destination(area,Exit::Roof),area.start}){
            auto shift=boxShift({pos.x-.3,pos.y,pos.z-.3},{pos.x+.3,pos.y+1.8,pos.z+.3},target);
            pos={pos.x+shift.x,pos.y+shift.y,pos.z+shift.z};
            CHECK(pos.x==target.x && pos.y==target.y && pos.z==target.z);
        }
    }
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
    auto tall=[=](Cell c){return c==center || c==center.above()?hay:air;};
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
    CHECK(!find(center,feet,{},.6,1.5,[=](Cell c){return c==center?oak:c.y==1?hay:air;}));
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
