// Build the provider with /LD /DTEST_EPIC_HOST and the Epic Fight source include path.
// Link the client to Interop.cpp. Both binaries belong only in the test directory.
#ifdef TEST_EPIC_HOST
#include "parcool_dodge.hpp"
using namespace epic::parcool;
static DodgeQueue queue;
static Stamp stamp{707,-1,83,1000,true};
static double pool;
static bool creative, equipped;
static int key;
extern "C" __declspec(dllexport) int EpicFight_InCombatV1(){return 1;}
extern "C" __declspec(dllexport) uint32_t EpicFight_ParcoolV1(uint64_t actor,int dim,EpicFightParcoolStateV1* out){
    if (actor!=stamp.actor || dim!=stamp.dim || !out || out->structSize!=sizeof(*out)) return 0;
    *out={sizeof(*out),1,actor,dim,stamp.gen,1,0,0,key,equipped,1,creative,1,pool,15.,4.,11.};
    return 1;
}
extern "C" __declspec(dllexport) uint32_t EpicFight_ParcoolDodgeV1(uint32_t op,EpicParcoolDodgeV1 const* q){
    EpicFightParcoolStateV1 f{};
    f.structSize=sizeof(f);
    EpicFight_ParcoolV1(stamp.actor,stamp.dim,&f);
    return queue.exchange(op,*q,stamp,&f);
}
extern "C" __declspec(dllexport) void configure(int nativeKey,bool slot,bool freeMode,double value){
    queue.reset(); key=nativeKey; equipped=slot; creative=freeMode; pool=value;
}
extern "C" __declspec(dllexport) const char* settle(int elapsed,bool eligible){
    stamp.time+=elapsed;
    bool queuedNative=key==82;
    if(queue.sharesEmptySlot(stamp,key,equipped))queuedNative=false;
    auto path=queue.settle(stamp,eligible&&!queuedNative,key,equipped,creative,pool,4.);
    return path.empty()?"":path.data();
}
extern "C" __declspec(dllexport) double stamina(){return pool;}
#else
#include "../src/Dodge.h"
#include "../src/Interop.h"
#include <Windows.h>
#include <bit>
#include <cassert>
#include <cstdio>
#include <string_view>
using namespace parcool;
int main(){
    HMODULE host=LoadLibraryW(L".\\fABsEpicFight.dll");
    assert(host);
    auto init=std::bit_cast<void(*)(int,bool,bool,double)>(GetProcAddress(host,"configure"));
    auto settle=std::bit_cast<char const*(*)(int,bool)>(GetProcAddress(host,"settle"));
    auto stamina=std::bit_cast<double(*)()>(GetProcAddress(host,"stamina"));
    assert(init && settle && stamina);
    unsigned cases=0;
    struct Direction { float forward,left; std::string_view clip; };
    constexpr Direction directions[]{
        {1.f,-.7f,"parcool.epic.roll_right"},
        {0.f,-1.f,"parcool.epic.roll_right"},
        {0.f,1.f,"parcool.epic.roll_left"},
        {1.f,0.f,"parcool.epic.roll_forward"},
        {-1.f,0.f,"parcool.epic.roll_backward"},
    };
    for(auto dir:directions) for(bool useStamina:{true,false})
    for (bool share:{false,true}) for(bool equipped:{false,true}) for(bool creative:{false,true})
    for (double balance:{3.,4.,11.}) for(int failure=0;failure<6;++failure) {
        init(share?82:75,equipped,creative,balance);
        auto f=interop::combatFrame(707,-1);
        assert(f.battle && f.handlesDodge && f.generation==83);
        Dodge::Combat c{707,-1,f.generation,82,f.nativeKey,dir.forward,dir.left,interop::dodgeExchange};
        Input input{.onGround=true};
        input.useStamina=useStamina;
        input.infinite=creative;
        Motion motion;
        Dodge action;
        auto tick=[&](bool held,bool allowed=true){
            action.step(input,motion,held,held?dir.forward:-1.f,held?dir.left:0.f,0.f,.1f,allowed,true,&c);
        };
        tick(false); tick(false); tick(true);
        assert(!action.started && !action.doing && !action.protects(false) && stamina()==balance);
        if (failure==1) action.reset();
        if (failure==2) tick(false,false);
        if (failure==3) {c.key=83; tick(false);}
        bool accept=!failure && !(share && equipped) && (creative || balance>=4.);
        std::string_view path=settle(failure==4?151:50,failure!=5);
        assert(path==(accept?dir.clip:std::string_view{}));
        assert(!*settle(1,true));
        tick(false);
        assert(action.started==accept && action.doing==accept);
        if (accept) {
            assert(dir.left==0 ? std::abs(action.x)<1.e-6 : action.x*dir.left>0);
            assert(dir.forward==0 ? std::abs(action.z)<1.e-6 : action.z*dir.forward>0);
        }
        for (int i=0;i<12;++i) {
            assert(action.protects(false)==(accept && i<7));
            assert(!action.protects(true));
            tick(false);
        }
        assert(!action.doing && motion.stamina==2000 && stamina()==(accept&&!creative?balance-4.:balance));
        ++cases;
    }
    // Unload after the offer and before the poll. Never fall back to
    // charging the local player for a request the host has not settled.
    init(75,false,false,11.);
    Input in{.onGround=true};
    Motion meter;
    Dodge pending;
    Dodge::Combat combat{707,-1,83,82,75,1.f,0.f,interop::dodgeExchange};
    for(int i=0;i<3;++i)pending.step(in,meter,i==2,1.f,0.f,0.f,.1f,true,true,&combat);
    assert(!pending.started && !pending.doing && stamina()==11.);
    FreeLibrary(host);
    pending.step(in,meter,false,1.f,0.f,0.f,.1f,true,true,&combat);
    assert(!pending.started && !pending.doing && meter.stamina==2000);
    assert(!interop::combatFrame(707,-1).battle);
    for(bool useStamina:{true,false}){
        in.useStamina=useStamina;
        meter.reset();
        Dodge solo;
        for(int i=0;i<3;++i)solo.step(in,meter,i==2,1.f,0.f,0.f,.1f);
        assert(solo.started && meter.stamina==(useStamina?1950:2000));
    }
    std::printf("PASS %u integrated Dodge cases using the optional host ABI\n",cases);
}
#endif
