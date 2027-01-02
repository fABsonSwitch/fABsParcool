#include "../src/Grapple.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <numbers>

namespace {
using namespace parcool::grapple;

int checks{};
void check(bool ok,int line) {
    ++checks;
    if (ok) return;
    std::fprintf(stderr,"Grapple check failed, line %d\n",line);
    std::exit(1);
}
#define CHECK(test) check((test),__LINE__)

struct World {
    std::optional<Hit> hit;
    int rays{},updates{},firsts{};
    bool blocked{};
    std::optional<Hit> operator()(Point,Point) { ++rays; return hit; }
    void update(Rope&,Point,Rules const&,bool first) { ++updates; firsts+=int(first); }
    bool clear(Point,Point) const { return !blocked; }
};

void targeting() {
    Aim aim{{0,0,0},{0,0,1},{}};
    Rules cfg;
    World world{};
    world.hit=Hit{{0,0,3},{0,0,-1}};
    auto t=find(world,aim,cfg);
    CHECK(t && !t->assisted && t->point[2]==2.91 && world.rays==1);
    world.hit->point[2]=2.999;
    CHECK(!find(world,aim,cfg) && world.rays==38);
    cfg.assistDegrees=0;
    CHECK(!find(world,aim,cfg) && world.rays==39);
    cfg.assistDegrees=14;
    aim.look={0.,1.,0.};
    auto preferred=ideal(aim,cfg.maxRange);
    CHECK(std::abs(length(preferred)-10.)<1.e-10 && preferred[2]>0);
    int count{};
    auto trace=[&](Point a,Point b)->std::optional<Hit>{
        CHECK(std::abs(length(sub(b,a))-48.)<1.e-9);
        ++count;
        if (count==2) return Hit{{20,0,0}};
        if (count==17) return Hit{preferred};
        return {};
    };
    t=find(trace,aim,cfg);
    CHECK(t && t->point==preferred && t->assisted && count==37);
    world.rays=0;
    Preview preview;
    for (int i=0;i<4;++i) preview.update(world,aim,cfg,true);
    CHECK(world.rays==41 && !preview.target);
    world.hit->point[2]=9.;
    preview.update(world,aim,cfg,true);
    CHECK(preview.target && preview.cooldown==0 && world.rays==42);
    preview.update(world,aim,cfg,false);
    CHECK(!preview.target && world.rays==42);
}

void flight() {
    World world{};
    Grapple g;
    Rules cfg;
    Input in{};
    in.aim.look={0,0,1};
    in.attackPressed=true;
    CHECK(!g.step(in,cfg,world) && g.phase==Phase::Idle && world.rays==0);
    in.held=true;
    CHECK(!g.step(in,cfg,world) && g.duration==12 && g.phase==Phase::Flying);
    in.attackPressed=false;
    for (int i=1;i<=18;++i) {
        CHECK(!g.step(in,cfg,world));
        CHECK(g.phase==(i<12?Phase::Flying:i<18?Phase::Retracting:Phase::Idle));
        CHECK(std::abs(g.progress(0)-(i<=12?i/12.f:(18-i)/6.f))<1.e-6);
    }
    CHECK(world.updates==0);
    world.hit=Hit{{0,6,0},{0,-1,0}};
    in.attackPressed=true;
    CHECK(!g.step(in,cfg,world) && g.duration==2);
    in.attackPressed=false;
    CHECK(!g.step(in,cfg,world));
    in.use=true;
    auto result=g.step(in,cfg,world);
    CHECK(result && (*result)[1]<0 && g.pulling && g.phase==Phase::Attached);
    CHECK(world.updates==6 && world.firsts==1);
    in.feet=add(in.feet,*result);
    in.jumpPressed=true;
    auto expected=clampSpeed(add(g.velocity,{0.,.36,0.}),1.6);
    CHECK(g.step(in,cfg,world)==expected && g.momentumTicks==30);
    CHECK(g.phase==Phase::Idle);
}

void swing() {
    Rules cfg;
    World world{};
    Input in{};
    in.held=true;
    in.horizontalLook={0,0,1};
    in.forward=1;
    Grapple g;
    g.fire(in.aim,Hit{{0.,1.4,10.}},cfg);
    g.ticks=g.duration-1;
    in.use=true;
    for(int i=0;i<6;++i) {
        auto move=g.step(in,cfg,world);
        CHECK(move && (*move)[2]>0 && g.phase==Phase::Attached);
        CHECK(length(g.velocity)<=cfg.maxSpeed+1.e-9 && length(*move)<=cfg.maxSpeed+1.e-9);
        CHECK(-dot(g.velocity,direction(g.rope.pivot,g.planned))<=cfg.pullLimit+1.e-9);
        in.feet=add(in.feet,*move);
    }
    double old=g.rope.freeLength();
    in.sneak=true;
    world.blocked=true;
    CHECK(g.step(in,cfg,world) && !g.pulling && g.rope.freeLength()>old && g.unresolved==6);
    CHECK(world.updates==48 && world.firsts==7);
    in.anchorGone=true;
    CHECK(g.step(in,cfg,world)==g.velocity && g.phase==Phase::Idle);
    auto cap=g.momentumCap;
    in.aim.velocity={cap*.91,.43,0};
    auto v=g.momentum(in,cfg);
    CHECK(v && std::abs((*v)[0]-cap*.98)<1.e-8 && (*v)[1]==.43);
    in.grounded=true;
    CHECK(!g.momentum(in,cfg) && g.momentumTicks==0);
    in={};
    g.rope.anchor=attachment(in.feet);
    g.planned=add(g.rope.anchor,{0.,0.,2.1});
    CHECK(!g.canStay(in,cfg));
    in.horizontalCollision=true;
    CHECK(g.canStay(in,cfg));
    g.tension=26.1;
    CHECK(!g.canStay(in,cfg));
    cfg.maxTension=0.;
    CHECK(g.canStay(in,cfg));
    g.phase=Phase::Attached;
    in.fluid=true;
    CHECK(g.stop(in,cfg,false)==scale(g.velocity,.25));
}

// A jump can open a glider on the tick that lets go of the rope.
void glider() {
    Rules cfg;
    World world{};
    for (bool jump : {false,true}) {
        Input in{};
        in.held=true;
        Grapple g;
        g.fire(in.aim,Hit{{0.,1.4,10.}},cfg);
        g.phase=Phase::Attached;
        g.velocity={.3,.1,.9};
        in.fallFlying=true;
        in.jumpPressed=jump;
        auto expected=jump ? clampSpeed(Point{.3,.1+cfg.boost,.9},cfg.maxSpeed) : g.velocity;
        CHECK(g.step(in,cfg,world)==expected && g.phase==Phase::Idle && g.momentumTicks==30);
        in.jumpPressed=false;
        in.aim.velocity=expected;
        CHECK(!g.step(in,cfg,world) && g.momentumTicks==0);
        in.attackPressed=true;
        CHECK(!g.step(in,cfg,world) && g.phase==Phase::Idle);
        // A hook still in the air ends without changing the speed.
        in.attackPressed=false;
        g.fire(in.aim,Hit{{0.,1.4,10.}},cfg);
        CHECK(!g.step(in,cfg,world) && g.phase==Phase::Idle && g.momentumTicks==0);
    }
}

// A cast from rest at the origin, one step before the hook lands. Nothing
// bends the rope here, so its pivot stays at the anchor.
struct Cast {
    Rules cfg;
    World world{};
    Input in{};
    Grapple g;

    explicit Cast(Point fromBody) {
        in.held=true;
        in.horizontalLook={0,0,1};
        g.fire(in.aim,Hit{add(attachment(in.feet),fromBody)},cfg);
        g.ticks=g.duration-1;
    }
    double distance() const { return length(sub(attachment(in.feet),g.rope.pivot)); }
    void run(int ticks) {
        while (ticks--) {
            auto move=g.step(in,cfg,world);
            CHECK(move && g.phase==Phase::Attached);
            in.feet=add(in.feet,*move);
        }
    }
};

// Java checks the held item first, then jump, then attack.
void release() {
    struct Case { bool held,jump,attack,boost; };
    for (auto const c : {Case{false,false,false,false},Case{false,true,false,false},Case{false,true,true,false},
                         Case{true,true,false,true},Case{true,true,true,true},Case{true,false,true,false}}) {
        Cast cast{{0,6,8}};
        cast.run(5);
        auto const before=cast.g.velocity;
        auto const expected=c.boost ? clampSpeed(add(before,{0.,.36,0.}),1.6) : before;
        CHECK(length(before)>.1);
        cast.in.held=c.held;
        cast.in.jumpPressed=c.jump;
        cast.in.attackPressed=c.attack;
        CHECK(cast.g.step(cast.in,cast.cfg,cast.world)==expected);
        CHECK(cast.g.phase==Phase::Idle && cast.g.momentumTicks==30);
        // The speed carries on, whatever is held now.
        cast.in.held=cast.in.jumpPressed=cast.in.attackPressed=false;
        cast.in.aim.velocity=scale(expected,.91);
        CHECK(cast.g.step(cast.in,cast.cfg,cast.world) && cast.g.momentumTicks==29);

        // In flight, or on the way back after a miss, every one just ends it.
        for (bool const missed : {false,true}) {
            Cast flying{{0,0,40}};
            if (missed) flying.g.target.reset();
            flying.g.ticks=missed ? flying.g.duration-1 : 3;
            CHECK(!flying.g.step(flying.in,flying.cfg,flying.world));
            CHECK(flying.g.phase==(missed ? Phase::Retracting : Phase::Flying));
            flying.in.held=c.held;
            flying.in.jumpPressed=c.jump;
            flying.in.attackPressed=c.attack;
            CHECK(!flying.g.step(flying.in,flying.cfg,flying.world));
            CHECK(flying.g.phase==Phase::Idle && flying.g.momentumTicks==0 && flying.world.updates==0);
        }
    }
}

void reeling() {
    // Straight up the pull is half of gravity, so a still player stays put.
    Cast hanging{{0,10,0}};
    hanging.run(20);
    double const still=hanging.distance();
    hanging.in.use=true;
    for (int i=0;i<20;++i) {
        hanging.run(1);
        CHECK(hanging.g.pulling && std::abs(hanging.distance()-still)<.01);
    }

    // Ten degrees up and 20 blocks away, the same key reels in nine blocks.
    Point const shallow{0,20.*std::sin(std::numbers::pi/18.),20.*std::cos(std::numbers::pi/18.)};
    Cast idle{shallow},pulled{shallow};
    pulled.in.use=true;
    idle.run(20);
    pulled.run(20);
    CHECK(!idle.g.pulling && std::abs(idle.distance()-20.)<.1);
    CHECK(pulled.distance()>10. && pulled.distance()<12.);

    // The pull starts just beyond the shortest rope.
    for (double const d : {1.5,1.51}) {
        Grapple g;
        Rules cfg;
        Input in{};
        in.use=true;
        g.rope.total=3.;
        auto const up=g.winch(in,cfg,{0,-1,0},{0,-d,0},1./6.);
        bool const pulls=d>1.5;
        CHECK(g.pulling==pulls && g.rope.freeLength()==(pulls ? d : 3.));
        CHECK(std::abs(up[1]-(pulls ? .04 : 0.))<1.e-5 && up[0]==0 && up[2]==0);
        g.pulling=false;
        auto const side=g.winch(in,cfg,{1,0,0},{d,0,0},1./6.);
        CHECK(g.pulling==pulls && std::abs(side[0]+(pulls ? .12 : 0.))<1.e-12);
    }
}

void lettingOut() {
    // The whole rope is at most 48 blocks, including the part around corners.
    for (double const wrapped : {0.,5.}) {
        double const limit=48.-wrapped;
        Cast cast{{0,limit-1.,0}};
        cast.run(1);
        cast.g.rope.wrapped=wrapped;
        cast.g.rope.total+=wrapped;
        double const old=cast.g.rope.freeLength();
        cast.in.sneak=true;
        cast.run(1);
        CHECK(std::abs(cast.g.rope.freeLength()-old-.35)<1.e-9);
        for (int i=0;i<20;++i) {
            cast.run(1);
            CHECK(cast.g.rope.freeLength()<=limit+1.e-9);
        }
        CHECK(std::abs(cast.g.rope.freeLength()-limit)<1.e-9 && !cast.g.pulling);
    }
    // A slack rope never gets more than two blocks ahead of the player.
    Cast slack{{0,0,20}};
    slack.in.sneak=true;
    for (int i=0;i<10;++i) {
        slack.run(1);
        CHECK(slack.g.rope.freeLength()<=slack.distance()+2.+1.e-9);
    }
    CHECK(slack.g.rope.freeLength()<20.05+10*.35-.5);
}
}

int main(){
    targeting();
    flight();
    swing();
    glider();
    release();
    reeling();
    lettingOut();
    std::printf("PASS %d grapple targeting, flight, pull, release and momentum checks\n",checks);
}
