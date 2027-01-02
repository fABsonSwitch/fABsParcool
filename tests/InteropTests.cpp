// Compile this file a second time with /LD /DPARCOOL_TEST_DLL for the optional
// isolated loader checks. See docs/Compatibility.md for the complete commands.
#ifdef PARCOOL_TEST_DLL
#define PARCOOL_VETO_EXPORTS
#endif
#include "../include/ParcoolApi.h"
#include "../include/EpicFightParcool.h"
#include "../include/EpicFightApi.h"
#include "../src/Interop.h"

#include <Windows.h>
#include <atomic>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <string_view>
#include <thread>

#if defined(PARCOOL_PLAYBACK_SDK_TEST) && !defined(PARCOOL_TEST_DLL)
#include <abi.h>
static_assert(PLAYBACK_API_VERSION == 1 && sizeof(PlaybackState) == 72);
static_assert(offsetof(PlaybackState, flags) == 8 && offsetof(PlaybackApiV1, getState) == 8);
#endif

#ifdef PARCOOL_TEST_DLL
namespace {
uint32_t mode{};
struct State {
    uint32_t size, version, flags, camera;
    int32_t playhead, total;
    float speed, alpha;
    double seconds;
    int64_t tick, followed, recorded;
    uint64_t generation;
};
static_assert(sizeof(State) == 72);
bool getState(State* state) {
    if (!state || state->size != sizeof(State)) return false;
    state->flags = mode & 0x3ffu;
    state->version = mode == 104 ? 2 : 1;
    if (mode == 105) state->size = 8;
    return mode != 106;
}
struct Prefix {
    uint32_t size, version;
    bool (*read)(State*);
};
} // namespace
extern "C" {
__declspec(dllexport) void testMode(uint32_t value) { mode = value; }
uint32_t fABsParcool_VetoV1(uint64_t actor) { return actor == 707 ? 1 : 0; }
__declspec(dllexport) int EpicFight_InCombatV1() { return mode == 1 || (mode >= 10 && mode <= 20); }
#ifndef PARCOOL_LEGACY_DLL
static uint32_t flips{};
__declspec(dllexport) uint32_t EpicFight_ParcoolFlipV1(uint64_t actor,int32_t dim,uint32_t gen,uint32_t direction) {
    if(actor!=707 || dim!=-1 || gen!=7 || direction<1 || direction>2)return 0;
    flips=flips*10+direction;
    return 1;
}
__declspec(dllexport) uint32_t ReadFlips(){return flips;}
__declspec(dllexport) uint32_t EpicFight_ParcoolV1(uint64_t actor,int32_t dim,EpicFightParcoolStateV1* out) {
    if(!out || out->structSize != sizeof(*out) || actor != 707 || dim != -1 || mode == 1)return 0;
    out->actor=mode==12?404:actor;
    out->generation=7;
    out->dimension=mode==13?0:dim;
    out->apiVersion=mode==14?2:1;
    out->combat=mode==15?0:1;
    out->inaction=mode==10?0:1;
    out->movementLocked=mode==11?0:1;
    if(mode==16)out->structSize=8;
    if(mode==17)out->movementLocked=2;
    if(mode==18)out->inaction=2;
    return mode==19?2:1;
}
#endif
__declspec(dllexport) int EpicFight_EmoteV1(uint64_t actor) { return mode == 3 && actor == 707; }
#if defined(PARCOOL_TREE_ONLY)
__declspec(dllexport) EpicFightApi const* EpicFight_GetApi(uint32_t minimum) {
    static EpicFightApi api{};
    if(minimum!=1 || mode==21)return nullptr;
    api.version=mode==22?0:1;
    api.structSize=mode==23?8:sizeof(api);
    api.treeRequested=[](){return mode==2?1:mode>=21?2:0;};
    if(mode==24)api.treeRequested=nullptr;
    return &api;
}
#else
__declspec(dllexport) uint32_t EpicFight_CameraV1(uint32_t slot, uint64_t actor) {
    return mode == 2 && !slot && !actor ? 2 : 1;
}
#endif
__declspec(dllexport) Prefix const* playback_acquire_api(uint32_t version) {
    static Prefix table{};
    if (version != 1 || mode == 100) return nullptr;
    table = {mode == 101 ? 8u : 40u, mode == 102 ? 2u : 1u, mode == 103 ? nullptr : getState};
    return &table;
}
}
#else
namespace {
using namespace parcool::interop;
int count{};
void check(bool ok, int line) {
    ++count;
    if (!ok) {
        std::printf("Interop failure at line %d\n", line);
        std::exit(1);
    }
}
#define CHECK(expr) check((expr), __LINE__)

void fixtureTests(ParcoolApiV1 const& api) {
    auto load = [](wchar_t const* path) {
        auto dll = LoadLibraryW(path);
        CHECK(dll && GetProcAddress(dll, "testMode"));
        return dll;
    };
    auto provider = load(L".\\TestProvider.dll");
    CHECK(!blocked(707)); // Exporting a symbol without opting in has no effect.
    CHECK(!api.setProvider(provider, 2));
    CHECK(api.setProvider(provider, 1));
    CHECK(api.setProvider(provider, 1));
    CHECK(blocked(707) && !blocked(303));
    reset();
    CHECK(blocked(707));
    CHECK(api.setProvider(provider, 0));
    CHECK(!blocked(707));
    CHECK(api.setProvider(provider, 1));
    CHECK(FreeLibrary(provider));
    CHECK(!GetModuleHandleW(L"TestProvider.dll"));
    CHECK(!blocked(707)); // Unexpected unload, no retained entry point.
    provider = load(L".\\TestProvider.dll");
    CHECK(!blocked(707)); // Stale path was pruned.
    CHECK(api.setProvider(provider, 1) && blocked(707));
    CHECK(api.setProvider(provider, 0));
    CHECK(FreeLibrary(provider));

    auto epic = load(L".\\fABsEpicFight.dll");
    auto setMode = std::bit_cast<void (*)(uint32_t)>(GetProcAddress(epic, "testMode"));
    setMode(1);
    CHECK(epicCombat() && !blocked(707));
    CHECK(!epicMenuOpen());
    auto fallback=[](CombatFrame f){return f.battle && !f.inaction && !f.movementLocked;};
    CHECK(fallback(combatFrame(707,-1)));
    setMode(10);
    auto lock=combatFrame(707,-1);
    CHECK(!combatFrame(0,-1).battle);
    CHECK(fallback(combatFrame(707,0)) && fallback(combatFrame(303,-1)));
    if(GetProcAddress(epic,"EpicFight_ParcoolV1")){
        CHECK(lock.battle && lock.movementLocked && !lock.inaction);
        setMode(11);
        auto inactive=combatFrame(707,-1);
        CHECK(inactive.battle && !inactive.movementLocked && inactive.inaction);
        auto flips=std::bit_cast<uint32_t (*)()>(GetProcAddress(epic,"ReadFlips"));
        CHECK(flips);
        combatFlip(707,-1,lock,false);
        combatFlip(707,-1,{},true);
        CHECK(flips()==0);
        combatFlip(707,-1,inactive,false);
        combatFlip(707,-1,inactive,true);
        CHECK(flips()==12);
        for(uint32_t invalid=12;invalid<=19;++invalid){
            setMode(invalid);
            CHECK(fallback(combatFrame(707,-1)));
        }
        setMode(20);
        auto both=combatFrame(707,-1);
        CHECK(both.battle && both.movementLocked && both.inaction);
    }else CHECK(fallback(lock));
    setMode(2);
    CHECK(!combatFrame(707,-1).battle);
    CHECK(!epicCombat() && blocked(707));
    CHECK(epicMenuOpen());
    setMode(3);
    CHECK(!epicMenuOpen());
    CHECK(blocked(707) && !blocked(303));
    if(GetProcAddress(epic,"EpicFight_GetApi")) {
        for(uint32_t invalid=21;invalid<=25;++invalid) {
            setMode(invalid);
            CHECK(!epicMenuOpen() && !blocked(707));
        }
    }
    CHECK(FreeLibrary(epic));
    CHECK(!GetModuleHandleW(L"fABsEpicFight.dll") && !blocked(707));
    CHECK(!epicMenuOpen());
    auto playback = load(L".\\playback.dll");
    setMode = std::bit_cast<void (*)(uint32_t)>(GetProcAddress(playback, "testMode"));
    for (auto flag : {0, 1, 2, 3, 64, 128, 256, 100, 101, 102, 103, 104, 105, 106}) {
        setMode(flag);
        CHECK(!replaying() && !blocked(707));
    }
    // The high bit separates valid combinations from the invalid API fixtures above.
#ifdef PARCOOL_PLAYBACK_SDK_TEST
    constexpr uint32_t stopMask = PLAYBACK_STATE_REPLAY_ACTIVE | PLAYBACK_STATE_REPLAY_PAUSED |
        PLAYBACK_STATE_EXPORTING | PLAYBACK_STATE_PREVIEWING | PLAYBACK_STATE_CATCHING_UP;
#else
    constexpr uint32_t stopMask = 4u | 8u | 16u | 32u | 512u;
#endif
    for (uint32_t flags = 0; flags < 1024; ++flags) {
        setMode(0x10000u | flags);
        bool const stop = (flags & stopMask) != 0;
        bool const sampled = replaying();
        CHECK(sampled == stop && blocked(707, sampled) == stop && blocked(707) == stop);
    }
    setMode(1);
    CHECK(!replaying() && !blocked(707));
    CHECK(FreeLibrary(playback));
    CHECK(!GetModuleHandleW(L"playback.dll") && !replaying() && !blocked(707));
}
} // namespace

int main(int argc, char** argv) {
    auto api = fABsParcool_GetApi(PARCOOL_API_VERSION);
    CHECK(api && api->structSize == sizeof(*api) && api->apiVersion == 1);
    CHECK(!fABsParcool_GetApi(0) && !fABsParcool_GetApi(2));
    CHECK(!api->setProvider(nullptr, 1));
    CHECK(!api->setProvider(GetModuleHandleW(nullptr), 1));
    CHECK(!api->readState(0, nullptr));
    ParcoolStateV1 out{};
    out.structSize = sizeof(out) - 1;
    CHECK(!api->readState(0, &out) && out.structSize == sizeof(out) - 1);
    out.structSize = sizeof(out);
    CHECK(!api->readState(0, &out));
    publish(707, true, false, 800, 2000, false);
    CHECK(api->readState(707, &out));
    CHECK(out.actor == 707 && out.running && !out.fastSwimming && !out.exhausted);
    CHECK(out.stamina == 800 && out.maximum == 2000 && out.apiVersion == 1 && !out.reserved);
    CHECK(!api->readState(303, &out) && !out.actor && !out.running);
    publish(303, false, true, 0, 2000, true);
    CHECK(api->readState(0, &out) && out.actor == 303 && out.fastSwimming && out.exhausted);
    reset();
    CHECK(!api->readState(303, &out) && !out.actor);
    CHECK(!epicCombat() && !replaying() && !blocked(707) && blocked(0));
    std::atomic<bool> start{};
    std::thread writer([&] {
        while (!start.load()) std::this_thread::yield();
        for (int i = 0; i < 30000; ++i) {
            publish(707, true, false, 800, 2000, false);
            publish(303, false, true, 0, 2000, true);
            reset();
        }
    });
    start = true;
    bool coherent = true;
    for (int i = 0; i < 30000; ++i) {
        if (!api->readState(0, &out)) coherent &= !out.actor;
        else coherent &= (out.actor == 707 && out.stamina == 800 && out.running && !out.fastSwimming)
                      || (out.actor == 303 && out.exhausted && !out.running && out.fastSwimming);
    }
    writer.join();
    CHECK(coherent);
    bool const fixtures = argc == 2 && std::string_view(argv[1]) == "--fixtures";
    if (fixtures) fixtureTests(*api);
    std::printf("PASS %d interop checks including 30000 concurrent reads, fixtures %s\n",
                count, fixtures ? "enabled" : "skipped");
}
#endif
