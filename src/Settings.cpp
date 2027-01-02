#include "Settings.h"
#ifndef PARCOOL_SETTINGS_TEST
#include "ll/api/mod/NativeMod.h"
#endif
#include <Windows.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <mutex>
#include <nlohmann/json.hpp>
#include <span>
#include <stdexcept>

namespace parcool::settings {
namespace {
using Json = nlohmann::ordered_json;
using Text = char const*;
namespace fs = std::filesystem;
constexpr Text id = "fABsParcool";
constexpr std::array<int, 3> movementCodes{VK_LCONTROL, VK_RCONTROL, 0};
constexpr std::array<int, 6> crawlCodes{'F', 'V', 'C', VK_F17, VK_F18, 0};
constexpr std::array<int, 6> hangCodes{VK_OEM_1,VK_OEM_MINUS,VK_OEM_PLUS,VK_F21,VK_F22,0};
constexpr std::array<int, 7> dodgeCodes{VK_OEM_3, VK_OEM_COMMA, VK_OEM_PERIOD, 'R', VK_F19, VK_F20, 0};
constexpr std::array<int, 7> menuCodes{VK_END, VK_DELETE, VK_F13, VK_F14, VK_F15, VK_F16, 0};
struct Binding {
    Text key, label, tip, choices;
    int Config::*field;
    std::span<int const> codes;
};
Binding bindings[]{
    {"fastMove", "Fast move", "Shared by fast run and fast swim. Choose Unbound to clear.",
     "Left Control\0Right Control\0Unbound\0", &Config::fastMove, movementCodes},
    {"crawlKey", "Crawl key", "Hold to crawl. C also copies coordinates and is unavailable in Full Keyboard Gameplay.",
     "F\0V\0C\0F17\0F18\0Unbound\0", &Config::crawlKey, crawlCodes},
    {"hangKey", "Grab key", "Hold to grab ledges, bars or poles, or to slide down walls. Right click stays available for item use and Epic Fight guard.",
     "Semicolon (US/UK)\0Minus\0Equals\0F21\0F22\0Unbound\0", &Config::hangKey, hangCodes},
    {"dodgeKey", "Dodge, breakfall and wall running", "Press to dodge. Hold for breakfall or horizontal wall running. TaCZ uses R for reload.",
     "Backtick (US)\0Comma\0Period\0R\0F19\0F20\0Unbound\0", &Config::dodgeKey, dodgeCodes},
    {"menuKey", "Learn actions shortcut", "Open Learn actions and Move HUD. Full Keyboard Gameplay reserves End.",
     "End\0Delete\0F13\0F14\0F15\0F16\0Unbound\0", &Config::menuKey, menuCodes}
};
constexpr std::size_t maxBytes = 65536;
std::atomic<Config> state{Config{}};
std::mutex lock;
fs::path path;
Json document = Json::object();
bool registered{};
enum class Request { none, move, learn };
std::atomic<Request> pending{Request::none};

struct Toggle {
    Text key, label, hint;
    bool Config::*field;
};
Toggle toggles[]{
    {"enabled", "Enable ParCool", "Turn ParCool movement on or off without changing your other settings.", &Config::enabled},
    {"fastRun", "Fast run", "Hold Fast move while running to move faster.", &Config::fastRun},
    {"fastSwim", "Fast swim", "Hold Fast move while swimming to move faster.", &Config::fastSwim},
    {"crawl", "Crawl", "Hold the crawl key to move through low spaces.", &Config::crawl},
    {"slide", "Slide", "Start crawling during a super sprint to slide forward.", &Config::slide},
    {"chargeJump", "Charge jump", "Stand still and hold Sneak to charge a higher jump.", &Config::chargeJump},
    {"longJump", "Long jump", "Tap and release Sneak during a sustained super sprint to leap forward.", &Config::longJump},
    {"trickJump", "Trick jump", "Allow trick animations when jumping during a super sprint or a quick direction change.", &Config::trickJump},
    {"breakfall", "Breakfall", "Hold the breakfall key as you land. Hold Forward too to roll.", &Config::breakfall},
    {"dodge", "Dodge", "Dodge while moving on the ground. On a shared key, an equipped Epic Fight dodge takes priority in combat.", &Config::dodge},
    {"vault", "Vault", "Automatically vault suitable obstacles during a super sprint.", &Config::vault},
    {"wallJump", "Wall jump", "Press Jump again while airborne beside a wall to push off it.", &Config::wallJump},
    {"wallRun", "Wall run", "Super sprint toward a wall, look up and hold Jump to run up it.", &Config::wallRun},
    {"horizontalWallRun", "Horizontal wall run", "Super sprint alongside a wall, jump and hold the dodge key in midair.", &Config::horizontalWallRun},
    {"dive", "Dive", "Sprint and jump over a clear drop, or hold Jump while falling.", &Config::dive},
    {"skydive", "Skydive", "Press Jump during a descending dive to spread your arms. Press again to tuck in.", &Config::skydive},
    {"hideInBlock", "Hide in block", "Aim at a pair of hay bales or matching leaves. Sneak and hold Crawl to hide. Release Crawl to leave.", &Config::hideInBlock},
    {"hangOn", "Hang on", "Hold the grab key beside a ledge. Move sideways to shimmy and release to let go.", &Config::hangOn},
    {"climbUp", "Climb up", "Press Jump while hanging to pull yourself onto the ledge.", &Config::climbUp},
    {"castaway", "Castaway", "Face the wall while hanging, hold Back and press Jump to spring away.", &Config::castaway},
    {"hangDown", "Hang down", "Hold the grab key in midair under a horizontal bar to hang and swing.", &Config::hangDown},
    {"poleClimb", "Pole climb", "Face a pole and hold the grab key. Move toward it to climb or away to descend.", &Config::poleClimb},
    {"slideDown", "Slide down", "Hold the grab key while falling beside a wall to slow your descent.", &Config::slideDown},
    {"grapple", "Grappling hook", "With a hook in hand, press Attack to fire or detach. Hold Use to reel in or Sneak to let out rope. Jump to release with a boost.", &Config::grapple},
    {"grappleTarget", "Grapple target", "Show where the hook will land, including targets found by aim assist.", &Config::grappleTarget},
    {"zipline", "Ride zipline", "Hold Grab while airborne near a cable. Jump or release Grab to let go.", &Config::zipline},
    {"damageWithoutGlove", "Friction damage without gloves", "Take friction damage on wall slides and powered ziplines unless you wear or hold Traceur's Gloves.", &Config::damageWithoutGlove},
    {"actionSounds", "Action sounds", "Play movement, grappling hook and zipline sounds.", &Config::actionSounds},
    {"superSprint", "Super sprint", "Allow actions that depend on sprint timing. Fast run controls your speed.", &Config::superSprint},
    {"enableActionsWithSprint", "Use regular sprint for actions",
     "Use regular sprint instead of fast run for super sprint timing.", &Config::enableActionsWithSprint},
    {"useStamina", "Use stamina", "Spend stamina while using movement actions.", &Config::useStamina},
    {"skillTree", "Skill tree", "Turn off to use actions without XP. Turn back on to resume your learned actions.", &Config::skillTree}
};
Toggle display[]{
    {"showAlways", "Always show stamina", "Keep the stamina display visible when full.", &Config::showAlways},
    {"hideAutomatically", "Hide automatically", "Hide the stamina display when it is no longer needed.", &Config::hideAutomatically},
    {"showStatus", "Show status", "Show movement status indicators.", &Config::showStatus}
};
struct ViewControl { Text key, label, tip; float Config::*field; double maximum; };
ViewControl grappleView[]{
    {"ropeSag","Rope sag","Set to zero to keep loose rope straight.",&Config::ropeSag,2.},
    {"grappleFov","Speed field of view","Widen the view with horizontal speed during a swing and after release. Zero disables zoom changes.",&Config::grappleFov,1.},
    {"grappleRoll","Camera lean","Tilt toward the grapple point while swinging. Zero keeps the horizon level.",&Config::grappleRoll,1.}
};
struct Axis { Text key, label, tip; float Config::*field; float initial; };
Axis axes[]{
    {"hudX", "Horizontal position", "Percentage from the left edge of the safe area.", &Config::hudX, .5f},
    {"hudY", "Height from bottom", "0% is the bottom of the safe area. 100% is the top.", &Config::hudY, 0.f}
};

void warn(Text message) noexcept {
#ifdef PARCOOL_SETTINGS_TEST
    (void)message;
#else
    try { ll::mod::NativeMod::current()->getLogger().warn("{}", message); }
    catch (...) {}
#endif
}

Config decode(Json const& source) {
    if (!source.is_object()) throw std::invalid_argument("Expected settings object");
    Config cfg;
    if (source.contains("targetIndicatorSize")) {
        auto const& size = source.at("targetIndicatorSize");
        if (!size.is_number_integer() || size < 3 || size > 64)
            throw std::invalid_argument("Grapple target size outside 3 to 64");
        cfg.targetIndicatorSize = size.get<int>();
    }
    for (auto const& control : grappleView) {
        if (!source.contains(control.key)) continue;
        auto const& value = source.at(control.key);
        if (!value.is_number() || !std::isfinite(value.get<double>()) || value < 0 || value > control.maximum)
            throw std::invalid_argument("Invalid grappling hook setting");
        cfg.*control.field = value.get<float>();
    }
    for (auto const& option : toggles) {
        if (source.contains(option.key)) cfg.*option.field = source.at(option.key).get<bool>();
    }
    for (auto const& option : display) {
        if (source.contains(option.key)) cfg.*option.field = source.at(option.key).get<bool>();
    }
    for (auto const& axis : axes) {
        if (!source.contains(axis.key)) continue;
        auto const& value = source.at(axis.key);
        if (!value.is_number()) throw std::invalid_argument("Expected numeric HUD position");
        double v = value.get<double>();
        if (!std::isfinite(v) || (v != -1 && (v < 0 || v > 1)))
            throw std::invalid_argument("Invalid HUD position");
        cfg.*axis.field = static_cast<float>(v);
    }
    if ((cfg.hudX < 0) != (cfg.hudY < 0)) throw std::invalid_argument("Incomplete HUD position");
    for (auto const& binding : bindings) {
        if (!source.contains(binding.key)) continue;
        auto const& key = source.at(binding.key);
        if (!key.is_number_integer() ||
            std::none_of(binding.codes.begin(), binding.codes.end(), [&](int code) { return key == code; }))
            throw std::invalid_argument("Invalid key assignment");
        cfg.*binding.field = key.get<int>();
    }
    return cfg;
}

// The temporary file stays on the same volume. Never truncate a player's existing settings.
void write(fs::path const& target, Json& original, Config const& cfg) {
    Json next = original;
    next["targetIndicatorSize"] = cfg.targetIndicatorSize;
    for (auto const& control : grappleView) next[control.key] = cfg.*control.field;
    for (auto const& option : toggles) next[option.key] = cfg.*option.field;
    for (auto const& option : display) next[option.key] = cfg.*option.field;
    for (auto const& axis : axes) next[axis.key] = cfg.*axis.field;
    for (auto const& binding : bindings) next[binding.key] = cfg.*binding.field;
    auto bytes = next.dump(2) + '\n';
    if (bytes.size() > maxBytes) throw std::length_error("Settings too large");
    auto temp = target;
    temp += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    auto file = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) throw std::runtime_error("Cannot create settings file");
    DWORD written{};
    bool ok = WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr)
           && written == bytes.size() && FlushFileBuffers(file);
    if (!CloseHandle(file) || !ok || !MoveFileExW(temp.c_str(), target.c_str(),
                                                  MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(temp.c_str());
        throw std::runtime_error("Cannot replace settings file");
    }
    original = std::move(next);
}

void save(void*) noexcept {
    try {
        std::lock_guard guard(lock);
        if (!path.empty()) write(path, document, current());
    } catch (...) { warn("Could not save config/parcool.json. Previous file retained."); }
}

// The v1 table is append-only. Read only the prefix up to unregister.
struct Api {
    using Action = void(*)(void*);
    template<class T> using Get = T(*)(void*);
    template<class T> using Set = void(*)(void*,T);
    uint32_t version, size;
    int (*beginScreen)(Text,Text);
    int (*addCategory)(Text,Text,Text);
    int (*addHeader)(Text,Text);
    int (*addBool)(Text,Text,Text,Text,Get<int>,Set<int>,void*);
    int (*addInt)(Text,Text,Text,Text,int64_t,int64_t,Get<int64_t>,Set<int64_t>,void*);
    int (*addFloat)(Text,Text,Text,Text,double,double,double,Text,Get<double>,Set<double>,void*);
    int (*addString)(Text,Text,Text,Text,uint32_t,void(*)(void*,char*,uint32_t),Set<Text>,void*);
    int (*addEnum)(Text,Text,Text,Text,Text,Get<int64_t>,Set<int64_t>,void*);
    int (*addButton)(Text,Text,Text,Text,Action,void*);
    int (*setOnSave)(Text,Action,void*);
    int (*setExternalScreen)(Text,Action,void*);
    int (*setMetadata)(Text,Text);
    int (*unregister)(Text);
};

struct Menu {
    HMODULE dll{};
    Api const* api{};
    Menu() {
        if (!GetModuleHandleExW(0, L"ModMenuBE.dll", &dll)) return;
        auto query = reinterpret_cast<Api const*(*)(uint32_t)>(GetProcAddress(dll, "ModMenu_GetApi"));
        auto p = query ? query(1) : nullptr;
        if (p && p->version >= 1 && p->size >= sizeof(Api) && p->unregister) api = p;
    }
    ~Menu() { if (dll) FreeLibrary(dll); }
};

int getToggle(void* data) noexcept {
    return current().*(static_cast<Toggle*>(data)->field);
}
void setToggle(void* data, int value) noexcept {
    std::lock_guard guard(lock);
    Config cfg = current();
    cfg.*(static_cast<Toggle*>(data)->field) = value != 0;
    state.store(cfg);
}
int64_t getKey(void* data) noexcept {
    auto const& binding = *static_cast<Binding*>(data);
    auto codes = binding.codes;
    return std::find(codes.begin(), codes.end(), current().*binding.field) - codes.begin();
}
void setKey(void* data, int64_t index) noexcept {
    auto const& binding = *static_cast<Binding*>(data);
    if (index < 0 || index >= static_cast<int64_t>(binding.codes.size())) return;
    std::lock_guard guard(lock);
    Config cfg = current();
    cfg.*binding.field = binding.codes[static_cast<std::size_t>(index)];
    state.store(cfg);
}

double getPosition(void* data) noexcept {
    auto const& axis = *static_cast<Axis*>(data);
    auto value = current().*axis.field;
    return 100.0 * (value < 0 ? axis.initial : value);
}
void setPosition(void* data, double percent) noexcept {
    if (!std::isfinite(percent)) return;
    std::lock_guard guard(lock);
    auto cfg = current();
    for (auto const& axis : axes)
        if (cfg.*axis.field < 0) cfg.*axis.field = axis.initial;
    cfg.*(static_cast<Axis*>(data)->field) = static_cast<float>(std::clamp(percent, 0., 100.) / 100.);
    state.store(cfg);
}

void setTargetSize(void*, int64_t size) noexcept {
    if (size < 3 || size > 64) return;
    std::lock_guard guard(lock);
    auto cfg = current();
    cfg.targetIndicatorSize = static_cast<int>(size);
    state.store(cfg);
}
double getViewControl(void* data) noexcept {
    return current().*(static_cast<ViewControl*>(data)->field);
}
void setViewControl(void* data, double value) noexcept {
    auto const& control = *static_cast<ViewControl*>(data);
    if (!std::isfinite(value) || value < 0 || value > control.maximum) return;
    std::lock_guard guard(lock);
    auto cfg = current();
    cfg.*control.field = static_cast<float>(value);
    state.store(cfg);
}

bool configure(Api const& api) {
    if (!api.beginScreen || !api.addCategory || !api.addBool || !api.addEnum || !api.addFloat ||
        !api.addInt || !api.addButton || !api.setOnSave ||
        !api.unregister || !api.beginScreen(id, "fABs ParCool")) return false;
    registered = true;
    if (!api.addCategory(id, "movement", "Movement")) return false;
    for (auto& t : toggles)
        if (!api.addBool(id, t.key, t.label, t.hint, getToggle, setToggle, &t)) return false;
    for (auto& b : bindings)
        if (!api.addEnum(id, b.key, b.label, b.tip, b.choices, getKey, setKey, &b)) return false;
    if (!api.addButton(id, "learn", "Learn actions", "Return to gameplay to choose actions to learn.",
                       [](void*) { pending.store(Request::learn); }, nullptr)) return false;
    if (!api.addCategory(id, "grappleView", "Grappling hook") ||
        !api.addInt(id, "targetIndicatorSize", "Target size", "Size of the landing marker in HUD pixels.",
                    3, 64, [](void*) -> int64_t { return current().targetIndicatorSize; }, setTargetSize, nullptr)) return false;
    for (auto& control : grappleView)
        if (!api.addFloat(id, control.key, control.label, control.tip, 0., control.maximum, .05, "%.2f",
                          getViewControl, setViewControl, &control)) return false;
    if (!api.addCategory(id, "hud", "Stamina HUD")) return false;
    for (auto& t : display)
        if (!api.addBool(id, t.key, t.label, t.hint, getToggle, setToggle, &t)) return false;
    for (auto& axis : axes)
        if (!api.addFloat(id, axis.key, axis.label, axis.tip,
                          0., 100., .5, "%.1f%%", getPosition, setPosition, &axis)) return false;
    return api.addButton(id, "moveHud", "Move HUD", "Return to gameplay to move the stamina display.",
                         [](void*) { pending.store(Request::move); }, nullptr) &&
           api.addButton(id, "resetHud", "Reset HUD position", "Restore the original stamina display position.",
                         [](void*) { pending.store(Request::none); moveHud(-1.f, -1.f); }, nullptr) &&
           api.setOnSave(id, save, nullptr);
}
} // namespace

Config current() noexcept { return state.load(); }

void moveHud(float x, float y) noexcept {
    if (!std::isfinite(x) || !std::isfinite(y)) return;
    bool reset = x == -1.f && y == -1.f;
    try {
        std::lock_guard guard(lock);
        if (path.empty()) return;
        auto cfg = current();
        cfg.hudX = reset ? -1.f : std::clamp(x, 0.f, 1.f);
        cfg.hudY = reset ? -1.f : std::clamp(y, 0.f, 1.f);
        write(path, document, cfg);
        state.store(cfg);
    } catch (...) { warn("Could not save the new HUD position. Previous position retained."); }
}
bool takeMoveRequest() noexcept {
    auto expected = Request::move;
    return pending.compare_exchange_strong(expected, Request::none);
}
bool takeLearnRequest() noexcept {
    auto expected = Request::learn;
    return pending.compare_exchange_strong(expected, Request::none);
}

bool start(fs::path const& configDir) noexcept {
    try {
        if (registered || configDir.empty()) return false;
        fs::create_directories(configDir);
        auto target = configDir / "parcool.json";
        Json loaded = Json::object();
        bool existing = fs::exists(target);
        if (existing) {
            if (!fs::is_regular_file(target) || fs::is_symlink(target) || fs::file_size(target) > maxBytes)
                return false;
            std::ifstream input(target, std::ios::binary);
            loaded = Json::parse(input);
        }
        auto next = decode(loaded);
        if (!existing) write(target, loaded, next);
        {
            std::lock_guard guard(lock);
            path = std::move(target);
            document = std::move(loaded);
            state.store(next);
            pending.store(Request::none);
        }
        Menu menu;
        if (menu.dll && (!menu.api || !configure(*menu.api))) {
            if (registered && (!menu.api || !menu.api->unregister(id))) return false;
            registered = false;
            warn("ModMenuBE controls unavailable. Edit config/parcool.json with Minecraft closed.");
        }
        return true;
    } catch (...) {
        warn("Could not load config/parcool.json. Check the saved settings and file permissions.");
        return false;
    }
}

bool stop() noexcept {
    try {
        if (registered) {
            Menu menu;
            if (menu.dll && (!menu.api || !menu.api->unregister(id))) return false;
            registered = false;
        }
        std::lock_guard guard(lock);
        path.clear();
        document.clear();
        pending.store(Request::none);
        state.store(Config{});
        return true;
    } catch (...) { return false; }
}
} // namespace parcool::settings
