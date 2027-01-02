#pragma once

#include <cstdint>

namespace parcool::interop {
// Punchy Moves decides when another mod may pose the local body.
using MovesReleaseFn = std::uint32_t (*)(std::uint32_t, std::uint64_t, std::int32_t) noexcept;
inline constexpr wchar_t movesModule[]  = L"fABsPunchyMoves.dll";
inline constexpr char    movesRelease[] = "PunchyMoves_ReleaseBodyV1";

// Only an exact 1 is a release. An older build without the function keeps the body.
inline bool movesKeepBody(MovesReleaseFn release, std::uint64_t actor, std::int32_t tick) noexcept {
    return !release || release(0, actor, tick) != 1;
}
} // namespace parcool::interop
