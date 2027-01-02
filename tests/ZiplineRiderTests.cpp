#include "../src/ZiplineRider.h"
#include "../src/Motion.h"
#include <cassert>
#include <cstdio>

using namespace parcool::zipline;
int main() {
    for(int a=-1;a<=1;++a)for(int b=-1;b<=1;++b)for(bool was:{false,true}){
        Supply supply;
        for(int x:{a,b})supply.sample(x<0?std::nullopt:std::optional<bool>(x==1));
        bool expected=a==1 || b==1 || ((a==-1 || b==-1) && was);
        assert(supply.resolve(was)==expected);
    }
    Connections graph;
    Hook a{{0,80,0}}, b{{16,80,0}};
    auto shape=Shape::create(a.point(),b.point(),Tension::Standard);
    assert(shape);
    graph.lines.push_back({a.cell,b.cell,Tension::Standard,5013478,*shape});
    auto& line=graph.lines[0];
    Rider r;
    Rider::Frame f;
    f.feet={8.5,80.5-1.98,.5};
    f.look={1,0,0};
    f.velocity={.25,.3,.4};
    assert(!r.tick(graph,f));
    f.held=true;
    for(bool powered:{false,true})for(bool wet:{false,true})for(bool crouch:{false,true})
    for(bool free:{false,true})for(bool creative:{false,true})for(int left:{1,2,3,50}){
        auto frame=f;
        frame.fluid=wet;
        line.powered=powered;
        Rider q;
        parcool::Motion meter;
        parcool::Input input;
        input.standing=!crouch;
        input.slowed=crouch;
        input.inFluid=wet;
        input.infinite=creative;
        input.useStamina=!free;
        meter.consume({},meter.stamina-left);
        meter.beginTick(input);
        int before=meter.stamina;
        assert(q.allowed(input,meter));
        assert(q.tick(graph,frame));
        assert(q.commitMove(true,input,meter));
        assert(meter.stamina==std::max(0,before-(free||creative?0:2)));
        assert(meter.exhausted==(!free && !creative && left<=2));
        meter.beginTick(input);
        assert(q.allowed(input,meter)==!meter.exhausted);
        before=meter.stamina;
        if(meter.exhausted)q.stop();
        else assert(q.tick(graph,frame));
        assert(!q.commitMove(false,input,meter) && !q.endpoints);
        assert(!q.commitMove(true,input,meter) && meter.stamina==before);
    }
    line.powered=false;
    for(auto flag:{&parcool::Input::onGround,&parcool::Input::swimPose,&parcool::Input::spectator,
                   &parcool::Input::flying,&parcool::Input::fallFlying}){
        parcool::Input blocked;
        blocked.*flag=true;
        assert(!Rider::allowed(blocked,{}));
    }
    std::puts("PASS 128 zipline cost, exhaustion and cancellation cases plus five blocked states");
    auto first=r.tick(graph,f);
    assert(first && std::abs((*first)[0]-8.745)<1.e-5 && std::abs((*first)[1]-f.feet[1])<1.e-5);
    assert(std::abs(r.motion.speed-.245)<1.e-6);
    assert(!r.dust(f.feet,{},f.height));
    f.forward=.2f;
    f.fluid=true;
    f.speedRatio=1.5;
    line.powered=true;
    assert(r.tick(graph,f) && r.powered);
    assert(std::abs(r.motion.speed-(.245*.8+.04+.015))<1.e-6);
    for(int i=-12;i<=12;++i){
        r.slope=float(i)/8;
        for(double sign:{-1.,1.}){
            auto d=r.dust({4,6,8},{.3*sign,-.25,-.4*sign},1.8);
            assert(d && std::abs(d->position[0]-(4-.3*sign))<1.e-8 &&
                   std::abs(d->position[1]-8.23)<1.e-8 &&
                   std::abs(d->position[2]-(8+.4*sign))<1.e-8);
            assert(std::abs(d->velocity[0]-.15*sign)<1.e-8 &&
                   std::abs(d->velocity[1]-(.25+.25*r.slope))<1.e-8 &&
                   std::abs(d->velocity[2]+.2*sign)<1.e-8);
        }
    }
    r.slope=0;
    assert(r.dust(f.feet,{},f.height)->velocity[1]==.25);
    f.jumpPressed=f.jump=true;
    assert(!r.tick(graph,f) && !r.endpoints);
    assert(!r.dust(f.feet,{},f.height));
    f.jumpPressed=false;
    for(int i=0;i<5;++i)assert(!r.tick(graph,f));
    assert(r.tick(graph,f));
    f.jump=false;
    f.collision=true;
    assert(!r.tick(graph,f));
    f.collision=false;
    for(int i=0;i<5;++i)assert(!r.tick(graph,f));
    assert(r.tick(graph,f));
    f.held=false;
    assert(!r.tick(graph,f));
    f.held=true;
    assert(r.tick(graph,f));
    assert(!r.tick(Connections{},f));
    // The first grab has the same inclusive bounds as a continuing ride.
    for(double direction:{-1.,1.}){
        Rider inbound;
        Rider::Frame hook;
        hook.held=true;
        hook.feet={direction<0?16.5:.5,80.5-1.98,.5};
        hook.velocity={.25*direction,0,0};
        auto goal=inbound.tick(graph,hook);
        if(!goal || !inbound.endpoints || std::abs((*goal)[0]-hook.feet[0]-.245*direction)>1.e-5){
            std::fprintf(stderr,"Failed inward grab at x=%g\n",hook.feet[0]);
            return 1;
        }
        hook.feet[0]-=.001*direction;
        Rider outside;
        assert(!outside.tick(graph,hook) && !outside.endpoints);
    }
    f.feet[0]=16.6;
    assert(!r.tick(graph,f));
    f.feet[0]=.4;
    assert(!r.tick(graph,f));
    f.feet[0]=.5;
    f.feet[2]=1.3;
    assert(!r.tick(graph,f));
    f.feet[2]=.5;
    f.velocity={};
    f.look={0,0,1};
    f.forward=0;
    f.left=-1;
    assert(r.tick(graph,f) && std::abs(r.motion.speed+.015)<1.e-6);
    assert(!r.tick(graph,f));
    assert(Rider::volume({})==0 && Rider::volume({.5,0,0})==.2f && Rider::volume({0,2,0})==1.f);
    parcool::Motion m;
    m.equipment(true,false);
    assert(m.staminaLimit==2400 && m.stamina==2000);
    parcool::Input in;
    in.onGround=true;
    for(int i=0;i<45;++i)m.step(in);
    assert(m.stamina==2400);
    m.equipment(true,true);
    assert(m.staminaLimit==2800 && m.stamina==2400);
    for(int i=0;i<45;++i)m.step(in);
    assert(m.stamina==2800);
    m.equipment(false,true);
    assert(m.staminaLimit==2400 && m.stamina==2400 && m.speedBonus()==0);
    m.running=true;
    assert(std::abs(m.speedBonus()-.023f)<1.e-7f);
    m.running=false;
    m.swimming=true;
    assert(std::abs(m.speedBonus()-.046f)<1.e-7f);
    m.equipment(false,false);
    assert(m.speedBonus()==.04f && !m.boots);
    assert(m.staminaLimit==2000 && m.stamina==2000);
    std::puts("Zipline grab, projection, drag, powered motion, release, collision, cooldown, removal, bounds, audio and glove stamina passed.");
}
