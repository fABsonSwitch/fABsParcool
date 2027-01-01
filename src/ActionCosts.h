#pragma once

// ParCoolActions defaults in 4.0.2.0. These are stamina units, independent
// of XP unlock prices. Each action decides when it enters a paying phase.
namespace parcool::costs {
struct Cost { int start, working, finish; };
inline constexpr Cost grapple{0,0,0};
inline constexpr Cost wall_jump{50,0,0};
inline constexpr Cost ride_zipline{0,2,0};
inline constexpr Cost wall_run{50,0,0};
inline constexpr Cost fast_run{0,2,0};
inline constexpr Cost super_sprint{0,0,0};
inline constexpr Cost vault{50,0,0};
inline constexpr Cost horizontal_wall_run{0,3,0};
inline constexpr Cost fast_swim{0,2,0};
inline constexpr Cost long_jump{50,0,0};
inline constexpr Cost dive{0,0,0};
inline constexpr Cost skydive{0,0,0};
inline constexpr Cost trick_jump{0,0,0};
inline constexpr Cost hide_in_block{0,0,0};
inline constexpr Cost crawl{0,0,0};
inline constexpr Cost slide{0,0,0};
inline constexpr Cost hang_on{0,3,0};
inline constexpr Cost climb_up{50,0,0};
inline constexpr Cost castaway{20,0,0};
inline constexpr Cost hang_down{0,0,0};
inline constexpr Cost pole_climb{0,1,0};
inline constexpr Cost slide_down{0,1,0};
inline constexpr Cost dodge{50,0,0};
inline constexpr Cost breakfall{50,0,0};
inline constexpr Cost charge_jump{0,0,50};
} // namespace parcool::costs
