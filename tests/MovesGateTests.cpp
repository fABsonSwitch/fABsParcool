#include "../src/MovesGate.h"

#include <cstdio>
#include <cstdlib>
#include <string_view>

using namespace parcool::interop;
static std::uint32_t answer, slot;
static std::uint64_t seenActor;
static std::int32_t  seenTick;
static std::uint32_t release(std::uint32_t s, std::uint64_t actor, std::int32_t tick) noexcept {
    slot      = s;
    seenActor = actor;
    seenTick  = tick;
    return answer;
}
#define CHECK(test) do { if (!(test)) { std::printf("failure line %d\n", __LINE__); std::exit(1); } } while (false)

int main() {
    CHECK(movesKeepBody(nullptr, 7, 20));
    for (std::uint32_t value : {0u, 1u, 2u, 0xffffffffu}) {
        answer = value;
        slot   = 9;
        CHECK(movesKeepBody(release, 0x100000007ull, -20) == (value != 1));
        CHECK(slot == 0 && seenActor == 0x100000007ull && seenTick == -20);
    }
    // These names are the contract with Punchy Moves 0.2.0-beta.5.
    CHECK(std::wstring_view(movesModule) == L"fABsPunchyMoves.dll");
    CHECK(std::string_view(movesRelease) == "PunchyMoves_ReleaseBodyV1");
    std::puts("PASS Moves body release, missing function and unknown answers");
}
