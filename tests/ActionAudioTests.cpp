#include "../src/ActionAudio.h"
#include "../src/ChargeJump.h"
#include "../src/Dodge.h"
#include <cstdio>
#include <cstdlib>
#include <string_view>

using namespace parcool;
static int checks;
#define CHECK(...) do { if(!(__VA_ARGS__)){std::printf("failure line %d\n",__LINE__);std::exit(1);}++checks;}while(false)

static bool only(audio::Starts const& s,std::string_view event,float volume=1.f) {
    auto const cues=audio::starts(s,true);
    return cues.count==1 && event==cues.begin()->event && cues.begin()->volume==volume &&
           cues.begin()->pitch==1.f && !audio::starts(s,false).count;
}

int main() {
    CHECK(!audio::starts({},true).count);
    CHECK(only({.dodge=true},"parcool.action.dodge"));
    CHECK(only({.vault=true},"parcool.action.vault"));
    CHECK(only({.longJump=true},"parcool.action.long_jump"));
    CHECK(only({.wallJump=true},"parcool.action.wall_jump"));
    CHECK(only({.wallRun=true},"parcool.action.wall_run"));
    CHECK(only({.chargeJump=true},"parcool.action.charge_jump"));
    CHECK(only({.hangOn=true},"parcool.action.hang_on"));
    CHECK(only({.hangDown=true},"parcool.action.hang_down"));
    CHECK(only({.climbUp=true},"parcool.action.climb_up"));
    CHECK(only({.breakfall=true,.fallDistance=6.5f},"parcool.action.breakfall",.5f));
    CHECK(only({.breakfall=true,.fallDistance=40.f},"parcool.action.breakfall"));
    CHECK(!audio::starts({.breakfall=true,.fallDistance=3.f},true).count);
    // Unlike a normal landing, a perfect one ignores the fall height.
    for(float fall:{0.f,3.f,10.f,40.f})
        CHECK(only({.breakfall=true,.perfect=true,.fallDistance=fall},"parcool.action.breakfall.perfect"));
    CHECK(!audio::starts({.perfect=true,.fallDistance=10.f},true).count);
    CHECK(audio::starts({.dodge=true,.breakfall=true,.fallDistance=10.f},true).count==2);

    // A held key gives one sound. Muting does not change the action or its cost.
    for(bool enabled:{true,false}) {
        Input input{.onGround=true};
        Motion motion;
        Dodge dodge;
        std::size_t heard=0;
        auto tick=[&](bool held,float forward) {
            dodge.step(input,motion,held,forward,0.f,0.f,.1f);
            heard+=audio::starts({.dodge=dodge.started},enabled).count;
        };
        tick(false,1.f);
        tick(false,1.f);
        tick(true,0.f); // no direction
        CHECK(!heard && motion.stamina==2000);
        tick(false,1.f);
        for(int i=0;i<32;++i)tick(true,1.f);
        CHECK(heard==(enabled?1u:0u) && motion.stamina==1950);
        tick(false,1.f);
        tick(true,1.f);
        CHECK(heard==(enabled?2u:0u) && motion.stamina==1900);
        tick(false,1.f);
        input.onGround=false;
        tick(true,1.f);
        CHECK(heard==(enabled?2u:0u));
    }
    // Java plays the charge sound when charging starts, not on the jump.
    Input input{.onGround=true};
    Motion motion;
    ChargeJump charge;
    std::size_t heard=0;
    for(int i=0;i<10;++i)charge.step(input,motion,false,0.f,0.f);
    for(int i=0;i<40;++i) {
        charge.step(input,motion,true,0.f,0.f);
        heard+=audio::starts({.chargeJump=charge.started},true).count;
    }
    CHECK(heard==1 && charge.doing);
    audio::DiveLoop wind;
    CHECK(!wind.tick(true,false,{}));
    CHECK(wind.tick(true,true,{0.,-.0001,0.}) && wind.volume==0.f);
    CHECK(wind.tick(true,true,{.5,-1.,.5}) && wind.volume==.5f);
    CHECK(wind.tick(true,true,{0.,-3.,0.}) && wind.volume==1.f);
    CHECK(wind.tick(true,false,{}) && wind.volume==1.f);
    for(int t=1;t<=6;++t){
        CHECK(wind.tick(true,false,{}));
        CHECK(std::abs(wind.volume-std::pow(.9f,t))<1.e-6);
    }
    CHECK(!wind.tick(true,false,{}) && wind.volume==0.f);
    CHECK(wind.tick(true,true,{1.,1.,1.}));
    CHECK(wind.tick(true,false,{}));
    CHECK(wind.tick(true,true,{1.,0.,0.}) && wind.fading==-1);
    CHECK(!wind.tick(false,true,{0.,-1.,0.}) && wind.volume==0.f);
    std::printf("PASS %d action sound checks\n",checks);
}
