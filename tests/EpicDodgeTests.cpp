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
    for (bool share:{false,true}) for(bool equipped:{false,true}) for(bool creative:{false,true})
    for (double balance:{3.,4.,11.}) for(int failure=0;failure<6;++failure) {
        init(share?82:75,equipped,creative,balance);
        auto f=interop::combatFrame(707,-1);
        assert(f.battle && f.handlesDodge && f.generation==83);
        Dodge::Combat c{707,-1,f.generation,82,f.nativeKey,1.f,-.7f,interop::dodgeExchange};
        Input input{.onGround=true};
        Motion motion;
        Dodge action;
        auto tick=[&](bool held,bool allowed=true){
            action.step(input,motion,held,held?1.f:-1.f,held?-1.f:0.f,0.f,.1f,allowed,true,&c);
        };
        tick(false); tick(false); tick(true);
        assert(!action.started && !action.doing && !action.protects(false) && stamina()==balance);
        if (failure==1) action.reset();
        if (failure==2) tick(false,false);
        if (failure==3) {c.key=83; tick(false);}
        bool accept=!failure && !(share && equipped) && (creative || balance>=4.);
        std::string_view path=settle(failure==4?151:50,failure!=5);
        assert(path==(accept?"parcool.epic.roll_right":""));
        assert(!*settle(1,true));
        tick(false);
        assert(action.started==accept && action.doing==accept);
        if (accept) assert(action.x<0 && action.z>0);
        for (int i=0;i<12;++i) {
            assert(action.protects(false)==(accept && i<7));
            assert(!action.protects(true));
            tick(false);
        }
        assert(!action.doing && motion.stamina==2000 && stamina()==(accept&&!creative?balance-4.:balance));
        ++cases;
    }
    FreeLibrary(host);
    assert(!interop::combatFrame(707,-1).battle);
    std::printf("PASS %u integrated Dodge cases using the optional host ABI\n",cases);
}
#endif
