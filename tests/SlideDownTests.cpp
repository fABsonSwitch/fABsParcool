#include "../src/SlideDown.h"
#include "../src/Friction.h"

#include <cstdio>
#include <cstdlib>
#include <limits>

namespace {
using namespace parcool;
int checks{};
void check(bool ok,int line) {
    ++checks;
    if (!ok) { std::printf("Slide Down failed at line %d\n",line); std::exit(1); }
}
#define CHECK(...) check((__VA_ARGS__),__LINE__)
bool near(double a,double b) { return std::abs(a-b)<1.e-6; }
struct Fixture {
    Input input;
    Motion motion;
    SlideDown slide;
    Wall::Frame frame{.direction={1,0},.velocity={4,-.5,8}};
    bool held=true, leftWall=false, allowed=true;
    float forward{},left{},speed=.1f;
    int probes{};
    void step() {
        slide.step(input,motion,held,leftWall,allowed,forward,left,speed,[&]{
            ++probes;
            return frame;
        });
    }
    void prime() {step();step();step();}
};

void eligibility() {
    Fixture f;
    f.step();f.step();
    CHECK(!f.slide.doing && !f.probes);
    f.step();
    CHECK(f.slide.doing && f.slide.started && !f.slide.finished);
    CHECK(f.motion.stamina==1999 && f.probes==1 && near(f.slide.beginningY,-.5));
    f.frame.velocity[1]=-.9;
    f.step();
    CHECK(f.slide.doing && !f.slide.started && !f.slide.finished && f.motion.stamina==1998);
    CHECK(near(f.slide.beginningY,-.5) && near(f.slide.y,-.81));
    f.leftWall=true;
    f.step();
    CHECK(!f.slide.doing && f.slide.finished && !f.slide.direction && !f.slide.x && !f.slide.y && !f.slide.z);
    f.leftWall=false;
    f.step();f.step();
    CHECK(!f.slide.doing && !f.slide.finished && f.probes==2);
    f.step();
    CHECK(f.slide.started && f.probes==3 && near(f.slide.beginningY,-.9));
    f.held=false;f.step();
    CHECK(f.slide.finished && f.motion.stamina==1997);
    for (auto flag:{&Input::onGround,&Input::inFluid,&Input::spectator,&Input::flying,&Input::fallFlying,
                    &Input::standing,&Input::enabled}) {
        Fixture g;
        g.input.*flag=!(g.input.*flag);
        g.prime();
        CHECK(!g.slide.doing && !g.probes && g.motion.stamina==2000);
    }
    Fixture g;
    g.allowed=false;g.prime();
    CHECK(!g.slide.doing && !g.probes);
    g.allowed=true;
    g.frame.velocity[1]=-1.e-4;g.step();
    CHECK(!g.slide.doing);
    g.frame.velocity[1]=-1.0001e-4;g.step();
    CHECK(g.slide.started);
    g.frame.velocity[1]=0;g.step();
    CHECK(g.slide.finished);
    g.frame.velocity[1]=-1;g.frame.direction={};g.prime();
    CHECK(!g.slide.doing);
    g.frame.direction={1,0};g.frame.loaded=false;g.step();
    CHECK(!g.slide.doing);
    g.frame.loaded=true;g.frame.velocity[1]=std::numeric_limits<double>::quiet_NaN();g.step();
    CHECK(!g.slide.doing);
    g.frame.velocity[1]=-1;g.motion.stamina=1;g.step();
    CHECK(g.slide.started && g.motion.exhausted);
    g.step();
    CHECK(g.slide.finished && !g.slide.doing);
    for(auto flag:{&Input::infinite,&Input::useStamina}) {
        Fixture h;
        h.input.*flag=!(h.input.*flag);
        h.prime();h.step();
        CHECK(h.slide.doing && h.motion.stamina==2000);
    }
}

void movement() {
    Fixture f;
    f.prime();
    CHECK(near(f.slide.x,.2) && near(f.slide.z,0) && near(f.slide.y,-.45));
    f.frame.direction={0,-1};
    f.forward=1;f.left=.5f;f.frame.friction=.9f;f.step();
    CHECK(near(f.slide.x,.01) && near(f.slide.z,-.18) && near(f.slide.y,-.45));
    f.frame.yaw=90;f.frame.friction=std::nextafter(.9f,1.f);f.step();
    CHECK(near(f.slide.x,-.02) && near(f.slide.z,-.19) && near(f.slide.y,-.475));
    f.frame.yaw=0;
    for (int sx:{-1,1}) for(int sz:{-1,1}) {
        f.frame.direction={sx,sz};
        f.step();
        CHECK(near(sx*f.slide.x+sz*f.slide.z,0));
        CHECK(near(f.slide.x,(.01-sx*sz*.02)*.5));
        f.frame.direction.protrusion=true;
        f.step();
        CHECK(near(f.slide.x,sx>0?.01:0) && near(f.slide.z,sz>0?.02:0));
        f.forward=-1;f.left=-.5f;f.step();
        CHECK(near(f.slide.x,sx<0?-.01:0) && near(f.slide.z,sz<0?-.02:0));
        f.forward=1;f.left=.5f;
    }
    f.frame.direction={};f.step();
    CHECK(f.slide.finished);
    f.slide.reset();
    CHECK(!f.slide.doing && !f.slide.started && !f.slide.finished);
}

void host() {
    SlideDown::Host h;
    float distance=10;
    h.start(-1,1.8f);
    CHECK(h.remaining==0 && !h.tick(distance,.6f,false) && near(distance,9));
    h.start(-2,1.8f);
    CHECK(h.remaining==3);
    for (int i=0;i<6;++i) {
        float const prev=distance;
        CHECK(near(h.tick(distance,.91f,false),i%2?0.f:.3f));
        CHECK(near(distance,prev*.95f));
    }
    CHECK(!h.remaining && !h.cooldown);
    h.start(-2,1.8f);
    CHECK(!h.tick(distance,.6f,true) && h.remaining==2 && !h.cooldown);
    CHECK(!h.tick(distance,.6f,false,false) && h.remaining==1 && !h.cooldown);
    CHECK(near(h.tick(distance,.6f,false),.3f));
    h.start(-1000,1.8f);
    CHECK(h.remaining==127 && !h.tick(distance,.6f,false) && h.remaining==127);
    h.reset();
    CHECK(!h.remaining && !h.cooldown);
    CHECK(near(SlideDown::retention(.6f,1.),0) && near(SlideDown::retention(.91f,1.),.5));
}
}
int main() {
    for(int tick=0;tick<20;++tick) {
        CHECK(parcool::poweredFrictionTick(true,true,tick)==(tick%4==0));
        CHECK(!parcool::poweredFrictionTick(false,true,tick));
        CHECK(!parcool::poweredFrictionTick(true,false,tick));
    }
    struct Body { int mInvulnerableTime; } original{9}, other{2};
    Body* active=&original;
    auto lookup=[&]{return active;};
    for(int ticks:{0,1,9,20}) {
        original.mInvulnerableTime=ticks;
        parcool::applyFriction(original,lookup,[&]{
            CHECK(original.mInvulnerableTime==0);
            original.mInvulnerableTime=10;
        });
        CHECK(original.mInvulnerableTime==ticks);
    }
    try {
        parcool::applyFriction(original,lookup,[]{throw 1;});
    } catch(int) {}
    CHECK(original.mInvulnerableTime==20);
    parcool::applyFriction(original,lookup,[&]{active=&other;});
    CHECK(other.mInvulnerableTime==2 && original.mInvulnerableTime==0);
    active=&original;
    original.mInvulnerableTime=5;
    parcool::applyFriction(original,lookup,[&]{active=nullptr;});
    CHECK(original.mInvulnerableTime==0);
    eligibility();movement();host();
    std::printf("PASS %d Slide Down checks\n",checks);
}
