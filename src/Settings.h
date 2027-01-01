#pragma once
#include <filesystem>

namespace parcool::settings {
struct Config {
    bool enabled{true};
    bool fastRun{true};
    bool fastSwim{true};
    bool crawl{true};
    bool chargeJump{true};
    bool longJump{true};
    bool slide{true};
    bool trickJump{true};
    bool breakfall{true};
    bool dodge{true};
    bool vault{true};
    bool wallJump{true};
    bool wallRun{true};
    bool horizontalWallRun{true};
    bool dive{true};
    bool skydive{true};
    bool hideInBlock{true};
    bool hangOn{true};
    bool climbUp{true};
    bool castaway{true};
    bool hangDown{true};
    bool poleClimb{true};
    bool slideDown{true};
    bool grapple{true};
    bool zipline{true};
    bool damageWithoutGlove{true};
    bool grappleTarget{true};
    bool actionSounds{true};
    int targetIndicatorSize{11};
    float ropeSag{1.f};
    float grappleFov{.6f},grappleRoll{.6f};
    int hangKey{0xba}; // VK_OEM_1 on Windows
    int crawlKey{'F'};
    int dodgeKey{0xC0}; // VK_OEM_3 (backtick on US keyboards)
    int fastMove{0xA2}; // Left Control. Right Control is 0xA3, zero is unbound.
    int menuKey{0x23}; // End
    bool useStamina{true};
    bool skillTree{true};
    bool superSprint{true};
    bool enableActionsWithSprint{false};
    bool showAlways{false};
    bool hideAutomatically{true};
    bool showStatus{true};
    float hudX{-1.f};
    float hudY{-1.f};
    // Full Keyboard Gameplay uses End for Look Center. Keep the saved choice.
    constexpr int menuBinding(bool fullKeyboard) const noexcept {
        return fullKeyboard && menuKey == 0x23 ? 0 : menuKey;
    }
    constexpr int crawlBinding(bool fullKeyboard) const noexcept {
        return fullKeyboard && crawlKey == 'C' ? 0 : crawlKey;
    }
    constexpr int dodgeBinding(bool /*fullKeyboard*/) const noexcept {
        return dodgeKey;
    }
    bool operator==(Config const&) const = default;
};

bool start(std::filesystem::path const& configDir) noexcept;
bool stop() noexcept;
Config current() noexcept;
// Call once on confirmation. (-1,-1) restores the original HUD placement.
void moveHud(float x, float y) noexcept;
// Poll only once gameplay input is active again. A button replaces any older request.
bool takeMoveRequest() noexcept;
bool takeLearnRequest() noexcept;
} // namespace parcool::settings
