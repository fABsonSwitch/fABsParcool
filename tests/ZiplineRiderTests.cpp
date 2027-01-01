#include "../src/ZiplineRider.h"
#include "../src/Motion.h"
#include <cassert>
#include <cstdio>

using namespace parcool::zipline;
int main() {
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
    auto first=r.tick(graph,f);
    assert(first && std::abs((*first)[0]-8.745)<1.e-5 && std::abs((*first)[1]-f.feet[1])<1.e-5);
    assert(std::abs(r.motion.speed-.245)<1.e-6);
    f.forward=.2f;
    f.fluid=true;
    f.speedRatio=1.5;
    line.powered=true;
    assert(r.tick(graph,f) && r.powered);
    assert(std::abs(r.motion.speed-(.245*.8+.04+.015))<1.e-6);
    f.jumpPressed=f.jump=true;
    assert(!r.tick(graph,f) && !r.endpoints);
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
    f.feet[0]=16.5;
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
    m.gloves(true);
    assert(m.staminaLimit==2400 && m.stamina==2000);
    parcool::Input in;
    in.onGround=true;
    for(int i=0;i<45;++i)m.step(in);
    assert(m.stamina==2400);
    m.gloves(false);
    assert(m.staminaLimit==2000 && m.stamina==2000);
    std::puts("Zipline grab, projection, drag, powered motion, release, collision, cooldown, removal, bounds, audio and glove stamina passed.");
}
