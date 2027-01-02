#include "Interop.h"

#define PARCOOL_API_EXPORTS
#include "../include/ParcoolApi.h"
#include "../include/EpicFightParcool.h"
#include "../include/EpicFightApi.h"

#include <Windows.h>
#include <array>
#include <bit>
#include <cstddef>
#include <memory>
#include <mutex>
#include <string>

namespace {
using std::uint32_t;
using std::uint64_t;

static_assert(sizeof(ParcoolStateV1) == 40 && offsetof(ParcoolStateV1, actor) == 8);
static_assert(sizeof(ParcoolApiV1) == 24);

// Never load a mod or retain its function pointers. Acquire one reference for
// each group of calls, including while the owner is being disabled.
struct Module {
    HMODULE handle{};

    explicit Module(wchar_t const* path) noexcept { GetModuleHandleExW(0, path, &handle); }
    explicit Module(void* address) noexcept {
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, static_cast<wchar_t const*>(address), &handle);
    }
    ~Module() { if (handle) FreeLibrary(handle); }
    Module(Module const&) = delete;
    Module& operator=(Module const&) = delete;

    template <class Fn>
    Fn find(char const* name) const noexcept {
        return handle ? std::bit_cast<Fn>(GetProcAddress(handle, name)) : nullptr;
    }
};

std::mutex stateMutex;
ParcoolStateV1 current{};

uint32_t readState(uint64_t actor, ParcoolStateV1* out) noexcept {
    if (!out || out->structSize < sizeof(*out)) return 0;
    std::lock_guard lock(stateMutex);
    if (!current.actor || (actor && current.actor != actor)) {
        *out = {};
        out->structSize = sizeof(*out);
        out->apiVersion = PARCOOL_API_VERSION;
        return 0;
    }
    *out = current;
    return 1;
}

// Discovery stores only paths supplied by loaded provider DLLs. The short
// registry copy keeps paths alive across withdrawal without holding a lock
// while querying another module. Only registration allocates a new path.
using Providers = std::array<std::shared_ptr<std::wstring const>, 16>;
std::mutex providerMutex;
Providers providers{};

uint32_t setProvider(void* module, uint32_t enabled) noexcept {
    if (!module || enabled > 1) return 0;
    Module owner(module);
    if (owner.handle != module || (enabled && !owner.find<ParcoolVetoFnV1>(PARCOOL_VETO_SYMBOL))) return 0;
    try {
        std::wstring path(32768, L'\0');
        auto length = GetModuleFileNameW(owner.handle, path.data(), static_cast<DWORD>(path.size()));
        if (!length || length >= path.size()) return 0;
        path.resize(length);
        std::lock_guard lock(providerMutex);
        auto empty = providers.end();
        for (auto it = providers.begin(); it != providers.end(); ++it) {
            if (!*it) {
                if (empty == providers.end()) empty = it;
            } else if (**it == path) {
                if (!enabled) it->reset();
                return 1;
            }
        }
        if (!enabled) return 1;
        if (empty == providers.end()) return 0;
        *empty = std::make_shared<std::wstring const>(std::move(path));
        return 1;
    } catch (...) {
        return 0;
    }
}

bool vetoed(uint64_t actor) noexcept {
    Providers snapshot;
    {
        std::lock_guard lock(providerMutex);
        snapshot = providers;
    }
    for (std::size_t i = 0; i < snapshot.size(); ++i) {
        auto const& path = snapshot[i];
        if (!path) continue;
        Module owner(path->c_str());
        auto veto = owner.find<ParcoolVetoFnV1>(PARCOOL_VETO_SYMBOL);
        if (!veto) {
            std::lock_guard lock(providerMutex);
            if (providers[i] == path) providers[i].reset();
        } else if (veto(actor) == 1) {
            return true;
        }
    }
    return false;
}

// Playback ABI v1. Only the function-table prefix through getState is read.
// The remaining 60 bytes of the 72-byte output are camera and timeline data.
struct alignas(8) PlaybackState {
    uint32_t structSize;
    uint32_t apiVersion;
    uint32_t flags;
    std::byte timeline[60];
};
struct PlaybackPrefix {
    uint32_t structSize;
    uint32_t apiVersion;
    bool (*getState)(PlaybackState*);
};
static_assert(sizeof(PlaybackState) == 72 && sizeof(PlaybackPrefix) == 16);
constexpr uint32_t replayActive = 1u << 2;
constexpr uint32_t replayPaused = 1u << 3;
constexpr uint32_t exporting    = 1u << 4;
constexpr uint32_t previewing   = 1u << 5;
constexpr uint32_t catchingUp   = 1u << 9;
} // namespace

extern "C" ParcoolApiV1 const* fABsParcool_GetApi(uint32_t version) {
    static constexpr ParcoolApiV1 api{sizeof(ParcoolApiV1), PARCOOL_API_VERSION, readState, setProvider};
    return version == PARCOOL_API_VERSION ? &api : nullptr;
}

namespace parcool::interop {
void publish(uint64_t actor, bool running, bool fastSwimming, float stamina,
             float maximum, bool exhausted) noexcept {
    std::lock_guard lock(stateMutex);
    current = {sizeof(ParcoolStateV1), PARCOOL_API_VERSION, actor, running, fastSwimming,
               stamina, maximum, exhausted, 0};
}

void reset() noexcept {
    std::lock_guard lock(stateMutex);
    current = {};
}

bool epicCombat() noexcept {
    Module epic(L"fABsEpicFight.dll");
    auto combat = epic.find<int (*)()>("EpicFight_InCombatV1");
    return combat && combat() == 1;
}

CombatFrame combatFrame(uint64_t actor, int32_t dimension) noexcept {
    static_assert(sizeof(EpicFightParcoolStateV1) == 88);
    Module epic(L"fABsEpicFight.dll");
    auto mode = epic.find<int (*)()>("EpicFight_InCombatV1");
    if (!actor || !mode || mode() != 1) return {};
    // Older builds report only battle mode. Keep existing action behaviour
    // when either simulation is absent or the actor has just changed worlds.
    CombatFrame const fallback{true, false, false};
    auto read = epic.find<EpicFightParcoolFnV1>("EpicFight_ParcoolV1");
    EpicFightParcoolStateV1 frame{};
    frame.structSize = sizeof(frame);
    if (!read || read(actor, dimension, &frame) != 1 || frame.apiVersion != 1 ||
        frame.structSize != sizeof(frame) || frame.actor != actor || frame.dimension != dimension ||
        frame.combat != 1 || frame.movementLocked > 1 || frame.inaction > 1) return fallback;
    return {true, frame.movementLocked != 0, frame.inaction != 0,
            epic.find<EpicParcoolDodgeFnV1>("EpicFight_ParcoolDodgeV1") != nullptr,
            frame.generation, frame.dodgeKey};
}

void combatFlip(uint64_t actor, int32_t dimension, CombatFrame const& frame, bool backward) noexcept {
    if (!actor || !frame.battle || frame.movementLocked) return;
    Module epic(L"fABsEpicFight.dll");
    auto send = epic.find<EpicFightParcoolFlipFnV1>("EpicFight_ParcoolFlipV1");
    if (send) send(actor, dimension, frame.generation, backward ? 2u : 1u);
}

std::uint32_t dodgeExchange(std::uint32_t op, EpicParcoolDodgeV1 const* data) noexcept {
    Module epic(L"fABsEpicFight.dll");
    auto send = epic.find<EpicParcoolDodgeFnV1>("EpicFight_ParcoolDodgeV1");
    return send ? send(op, data) : static_cast<uint32_t>(EPC_DENIED);
}

bool replaying() noexcept {
    Module playback(L"playback.dll");
    auto acquire = playback.find<PlaybackPrefix const* (*)(uint32_t)>("playback_acquire_api");
    auto api = acquire ? acquire(1) : nullptr;
    if (!api || api->structSize < sizeof(PlaybackPrefix) || api->apiVersion != 1 || !api->getState)
        return false;
    PlaybackState state{};
    state.structSize = sizeof(state);
    if (!api->getState(&state) || state.structSize != sizeof(state) || state.apiVersion != 1) return false;
    return (state.flags & (replayActive | replayPaused | exporting | previewing | catchingUp)) != 0;
}

// Actor zero queries modal input independently of the player's combat mode.
// A shoulder camera alone must never hide the stamina or targeting HUD.
static bool hasMenu(Module const& epic) noexcept {
    auto camera = epic.find<uint32_t (*)(uint32_t, uint64_t)>("EpicFight_CameraV1");
    if (camera) return (camera(0, 0) & 2u) != 0;
    // 1.0.2 only exposes the skill tree through the progression API.
    auto get = epic.find<EpicFightGetApiFn>("EpicFight_GetApi");
    auto api = get ? get(1) : nullptr;
    return api && api->version >= 1 && api->structSize >= sizeof(EpicFightApi) &&
           api->treeRequested && api->treeRequested() == 1;
}

bool epicMenuOpen() noexcept {
    return hasMenu(Module(L"fABsEpicFight.dll"));
}

bool blocked(uint64_t actor, bool playbackActive) noexcept {
    if (!actor || playbackActive) return true;
    {
        Module epic(L"fABsEpicFight.dll");
        auto emote = epic.find<int (*)(uint64_t)>("EpicFight_EmoteV1");
        if (hasMenu(epic) || (emote && emote(actor) == 1)) return true;
    }
    return vetoed(actor);
}
} // namespace parcool::interop
