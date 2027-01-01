// Standalone Windows test translation unit. Compile this file alone with C++20 and nlohmann/json.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define PARCOOL_SETTINGS_TEST
#include "../src/Settings.cpp"
#include <cstring>
#include <iostream>
#include <limits>
#include <map>
#include <string_view>

namespace parcool::settings {
namespace {
void check(bool value, Text what) {
    if (!value) throw std::runtime_error(what);
}
template<class T> struct Widget {
    Api::Get<T> read{};
    Api::Set<T> change{};
    void* data{};
    T get() const { return read(data); }
    void set(T value) const { change(data, value); }
};
std::map<std::string, Widget<int>> switches;
std::map<std::string, Widget<double>> sliders;
Widget<int64_t> targetSize;
std::map<std::string, Api::Action> buttons;
Widget<int64_t> binding, shortcut, crawlShortcut, dodgeShortcut, hangShortcut;
Api::Action commit{};

Api callbacks() {
    Api api{};
    api.beginScreen = [](Text mod, Text) -> int { return std::string_view(mod) == id; };
    api.addCategory = [](Text, Text, Text) { return 1; };
    api.addBool = [](Text, Text key, Text, Text tip, Api::Get<int> get, Api::Set<int> set, void* data) -> int {
        return *tip && switches.emplace(key, Widget<int>{get, set, data}).second;
    };
    api.addEnum = [](Text, Text key, Text, Text, Text choices, Api::Get<int64_t> get,
                     Api::Set<int64_t> set, void* data) -> int {
        if (std::string_view(key) == "fastMove") {
            constexpr char menu[] = "Left Control\0Right Control\0Unbound\0";
            if (std::memcmp(choices, menu, sizeof(menu))) return 0;
            binding = {get, set, data};
        } else if (std::string_view(key) == "crawlKey") {
            constexpr char menu[] = "F\0V\0C\0F17\0F18\0Unbound\0";
            if (std::memcmp(choices, menu, sizeof(menu))) return 0;
            crawlShortcut = {get, set, data};
        } else if (std::string_view(key) == "hangKey") {
            constexpr char menu[] = "Semicolon (US/UK)\0Minus\0Equals\0F21\0F22\0Unbound\0";
            if (std::memcmp(choices, menu, sizeof(menu))) return 0;
            hangShortcut = {get, set, data};
        } else if (std::string_view(key) == "dodgeKey") {
            constexpr char menu[] = "Backtick (US)\0Comma\0Period\0R\0F19\0F20\0Unbound\0";
            if (std::memcmp(choices, menu, sizeof(menu))) return 0;
            dodgeShortcut = {get, set, data};
        } else {
            constexpr char menu[] = "End\0Delete\0F13\0F14\0F15\0F16\0Unbound\0";
            if (std::string_view(key) != "menuKey" || std::memcmp(choices, menu, sizeof(menu))) return 0;
            shortcut = {get, set, data};
        }
        return 1;
    };
    api.addInt = [](Text, Text key, Text, Text, int64_t lo, int64_t hi,
                    Api::Get<int64_t> get, Api::Set<int64_t> set, void* data) -> int {
        targetSize = {get,set,data};
        return std::string_view(key)=="targetIndicatorSize" && lo==3 && hi==64;
    };
    api.addFloat = [](Text, Text key, Text, Text, double minimum, double maximum, double step, Text format,
                      Api::Get<double> get, Api::Set<double> set, void* data) -> int {
        if (std::string_view(key)=="ropeSag" || std::string_view(key)=="grappleFov" || std::string_view(key)=="grappleRoll")
            return minimum==0 && maximum==(std::string_view(key)=="ropeSag"?2.:1.) && step==.05 &&
                   sliders.emplace(key, Widget<double>{get,set,data}).second;
        return minimum == 0 && maximum == 100 && step == .5 && std::string_view(format) == "%.1f%%" &&
               sliders.emplace(key, Widget<double>{get, set, data}).second;
    };
    api.addButton = [](Text, Text key, Text, Text, Api::Action action, void* data) -> int {
        return !data && buttons.emplace(key, action).second;
    };
    api.setOnSave = [](Text, Api::Action action, void* data) -> int {
        commit = action;
        return !data;
    };
    api.unregister = [](Text) { return 1; };
    return api;
}
std::string readText(fs::path const& file) {
    std::ifstream f(file,std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}
void storeText(fs::path const& file, std::string const& text) {
    std::ofstream f(file,std::ios::binary);
    f << text;
    check(f.good(),"write test input");
}
void exercise(fs::path const& folder) {
    auto file = folder/"parcool.json";
    check(start(folder) && current()==Config{} && fs::exists(file), "fresh settings");
    auto doc = Json::parse(readText(file));
    check(doc.size()==46 && doc.at("damageWithoutGlove")==true &&
          doc.at("zipline")==true && doc.at("grapple")==true && doc.at("grappleTarget")==true &&
          doc.at("grappleFov").get<float>()==.6f && doc.at("grappleRoll").get<float>()==.6f &&
          doc.at("actionSounds")==true && doc.at("targetIndicatorSize")==11 && doc.at("ropeSag")==1 &&
          doc.at("menuKey")==VK_END && doc.at("fastMove")==VK_LCONTROL && doc.at("enabled")==true &&
          doc.at("hangDown")==true && doc.at("poleClimb")==true && doc.at("slideDown")==true &&
          doc.at("hangKey")==VK_OEM_1 && doc.at("climbUp")==true && doc.at("hangOn")==true && doc.at("castaway")==true &&
          doc.at("dive")==true && doc.at("skydive")==true && doc.at("hideInBlock")==true &&
          doc.at("wallJump")==true && doc.at("wallRun")==true && doc.at("horizontalWallRun")==true &&
          doc.at("dodge")==true && doc.at("vault")==true &&
          doc.at("dodgeKey")==VK_OEM_3 && doc.at("breakfall")==true &&
          doc.at("slide")==true && doc.at("trickJump")==true &&
          doc.at("crawlKey")=='F' && doc.at("crawl")==true && doc.at("chargeJump")==true && doc.at("longJump")==true &&
          doc.at("superSprint")==true && doc.at("enableActionsWithSprint")==false &&
          doc.at("fastRun")==true && doc.at("fastSwim")==true && doc.at("useStamina")==true &&
          doc.at("skillTree")==true && doc.at("showAlways")==false && doc.at("hideAutomatically")==true &&
          doc.at("showStatus")==true && doc.at("hudX")==-1 && doc.at("hudY")==-1, "default values");
    check(stop(),"stop without ModMenuBE");
    storeText(file,R"({"future":{"data":[1,2]},"fastRun":false})");
    check(start(folder) && !current().fastRun && current().fastSwim,"load missing fields with defaults");
    auto api=callbacks();
    check(configure(api) && switches.size()==35 && sliders.size()==5 && buttons.size()==3 && commit,
          "ModMenuBE controls");
    auto sag=sliders.at("ropeSag");
    check(targetSize.get()==11 && sag.get()==1.,"defaults in old profile");
    targetSize.set(3); sag.set(0.);
    check(targetSize.get()==3 && sag.get()==0.,"minimum grapple settings");
    targetSize.set(64); sag.set(2.);
    for (int v : {-1,2,65}) targetSize.set(v);
    for (double v : {-.01,2.01,std::numeric_limits<double>::quiet_NaN()}) sag.set(v);
    check(targetSize.get()==64 && sag.get()==2. && current().hudX==-1.f,"bounds and HUD independence");
    targetSize.set(21); sag.set(.75);
    sliders.at("grappleRoll").set(0.);
    sliders.at("grappleFov").set(.25);
    sliders.at("grappleRoll").set(-.1);
    sliders.at("grappleFov").set(1.1);
    switches.at("actionSounds").set(0);
    for (auto const& [key, option] : switches) {
        auto startValue=option.get();
        option.set(!startValue);
        check(option.get()!=startValue,"toggle");
        option.set(startValue);
        check(option.get()==startValue,"restore toggle");
    }
    binding.set(1);
    check(current().fastMove==VK_RCONTROL && binding.get()==1,"right control");
    for (int invalid : {-1,3,int('P'),int('A'),VK_CONTROL,VK_LCONTROL}) binding.set(invalid);
    check(current().fastMove==VK_RCONTROL,"invalid enum index");
    binding.set(2);
    check(current().fastMove==0 && binding.get()==2,"unbound");
    binding.set(0);
    check(current().fastMove==VK_LCONTROL && binding.get()==0,"left control restored");
    binding.set(1);
    check(current().menuBinding(false)==VK_END && current().menuBinding(true)==0 &&
          current().menuKey==VK_END,"full keyboard reserves End");
    int index=0;
    for (int key : {VK_END,VK_DELETE,VK_F13,VK_F14,VK_F15,VK_F16,0}) {
        shortcut.set(index);
        check(shortcut.get()==index && current().menuBinding(false)==key &&
              current().menuBinding(true)==(key==VK_END?0:key),"learn action shortcut");
        ++index;
    }
    shortcut.set(0);
    check(current().menuKey==VK_END,"End restored");
    shortcut.set(1);
    check(current().menuKey==VK_DELETE && current().fastMove==VK_RCONTROL,"independent keys");
    index=0;
    for (int key : {int('F'),int('V'),int('C'),VK_F17,VK_F18,0}) {
        crawlShortcut.set(index);
        check(crawlShortcut.get()==index && current().crawlKey==key && current().crawlBinding(false)==key &&
              current().crawlBinding(true)==(key=='C'?0:key),"crawl shortcut");
        ++index;
    }
    crawlShortcut.set(1);
    for (int invalid : {-1,6,VK_END,int('F')}) crawlShortcut.set(invalid);
    check(current().crawlKey=='V' && current().menuKey==VK_DELETE && current().fastMove==VK_RCONTROL,
          "crawl shortcut independent and invalid choices ignored");
    index=0;
    for (int key : {VK_OEM_3,VK_OEM_COMMA,VK_OEM_PERIOD,int('R'),VK_F19,VK_F20,0}) {
        dodgeShortcut.set(index);
        check(dodgeShortcut.get()==index && current().dodgeKey==key && current().dodgeBinding(false)==key &&
              current().dodgeBinding(true)==key,"dodge and breakfall shortcut");
        ++index;
    }
    dodgeShortcut.set(2);
    for (int invalid : {-1,7,VK_END,int('R')}) dodgeShortcut.set(invalid);
    check(current().dodgeKey==VK_OEM_PERIOD && current().crawlKey=='V' && current().breakfall,
          "breakfall shortcut independent and invalid choices ignored");
    switches.at("breakfall").set(0);
    check(!current().breakfall && current().crawl && current().dodge,"independent breakfall toggle");
    switches.at("dodge").set(0);
    check(!current().dodge && current().vault,"independent dodge toggle");
    switches.at("vault").set(0);
    check(!current().vault,"vault off");
    switches.at("wallJump").set(0);
    check(!current().wallJump && current().wallRun,"independent wall jump toggle");
    switches.at("wallRun").set(0);
    check(!current().wallRun && current().horizontalWallRun,"independent vertical wall run toggle");
    switches.at("horizontalWallRun").set(0);
    check(!current().horizontalWallRun,"horizontal wall run off");
    check(hangShortcut.get()==0,"default grab key");
    int nextHang=0;
    for(int code:{VK_OEM_1,VK_OEM_MINUS,VK_OEM_PLUS,VK_F21,VK_F22,0}){
        hangShortcut.set(nextHang);
        check(current().hangKey==code && hangShortcut.get()==nextHang,"grab key remap");
        ++nextHang;
    }
    hangShortcut.set(2);
    hangShortcut.set(6);
    check(current().hangKey==VK_OEM_PLUS,"invalid grab index");
    switches.at("climbUp").set(0);
    check(!current().climbUp && current().castaway && current().hangOn,"climb independent");
    switches.at("castaway").set(0);
    switches.at("hangOn").set(0);
    check(!current().hangOn && !current().castaway && current().crawl,"grab and castaway switches");
    check(current().hangDown && current().poleClimb && current().slideDown,"shared grab defaults in older settings");
    check(current().grapple,"existing settings enable the hook");
    switches.at("grapple").set(0);
    check(current().zipline,"grapple does not disable riding");
    check(current().damageWithoutGlove,"old profiles retain Java friction damage");
    switches.at("damageWithoutGlove").set(0);
    check(!current().damageWithoutGlove && current().zipline && current().slideDown,
          "turning off friction keeps both actions");
    switches.at("zipline").set(0);
    check(!current().grapple && current().hangDown,"hook does not interfere with grab");
    switches.at("hangDown").set(0);
    check(!current().hangDown && current().poleClimb && current().slideDown,"independent hang down");
    switches.at("poleClimb").set(0);
    check(!current().poleClimb && current().slideDown,"independent pole climb");
    switches.at("slideDown").set(0);
    check(!current().slideDown && current().slide && current().hangKey==VK_OEM_PLUS,"wall slide keeps slide and grab key");
    switches.at("skydive").set(0);
    switches.at("hideInBlock").set(0);
    check(!current().hideInBlock && current().crawl==doc.at("crawl").get<bool>(),"hide off independently");
    check(current().dive && !current().skydive,"skydive off independently");
    switches.at("dive").set(0);
    check(!current().dive,"dive off");
    switches.at("crawl").set(0);
    switches.at("chargeJump").set(0);
    check(!current().crawl && !current().chargeJump && current().longJump,"independent charge and long jump");
    switches.at("longJump").set(0);
    check(!current().longJump,"long jump off");
    check(current().slide && current().trickJump,"missing action settings default on");
    switches.at("slide").set(0);
    check(!current().slide && current().trickJump,"independent slide toggle");
    switches.at("trickJump").set(0);
    check(!current().trickJump,"trick jump off");
    switches.at("enabled").set(0);
    switches.at("superSprint").set(0);
    switches.at("enableActionsWithSprint").set(1);
    check(!current().superSprint && current().enableActionsWithSprint && !current().fastRun && current().fastSwim,
          "super sprint, fast run and swim are independent");
    switches.at("useStamina").set(0);
    switches.at("skillTree").set(0);
    switches.at("showAlways").set(1);
    switches.at("hideAutomatically").set(0);
    switches.at("showStatus").set(0);
    sliders.at("hudX").set(12.5);
    check(current().hudX==.125f && current().hudY==0.f,"first custom position from bottom");
    sliders.at("hudY").set(62.5);
    sliders.at("hudX").set(std::numeric_limits<double>::quiet_NaN());
    check(sliders.at("hudX").get()==12.5 && sliders.at("hudY").get()==62.5,"percent conversion");
    buttons.at("moveHud")(nullptr);
    check(!takeLearnRequest() && takeMoveRequest() && !takeMoveRequest(),"move request consumed once");
    buttons.at("moveHud")(nullptr);
    buttons.at("learn")(nullptr);
    check(!takeMoveRequest() && takeLearnRequest() && !takeLearnRequest(),"newest request wins");
    commit(nullptr);
    auto saved=current();
    check(Json::parse(readText(file)).at("future").at("data").size()==2,"preserve unknown fields");
    check(stop() && start(folder) && current()==saved,"all settings survive restart");
    check(!current().zipline,"zipline toggle survives restart");
    check(!current().damageWithoutGlove,"friction preference survives restart");
    check(targetSize.get()==21 && sag.get()==.75 && !current().actionSounds,"grapple settings survive restart");
    check(current().grappleFov==.25f && current().grappleRoll==0.f,"independent camera settings survive restart");
    moveHud(-.1f,1.3f);
    check(current().hudX==0 && current().hudY==1,"clamp editor coordinates");
    moveHud(.25f,.75f);
    moveHud(std::numeric_limits<float>::infinity(),0);
    check(stop() && start(folder) && current().hudX==.25f && current().hudY==.75f,"persist editor position");
    auto before=readText(file);
    auto temp=file;
    temp += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    storeText(temp,"occupied");
    moveHud(.9f,.9f);
    check(readText(file)==before && readText(temp)=="occupied" && current().hudX==.25f,
          "failed save leaves both files intact");
    fs::remove(temp);
    buttons.at("moveHud")(nullptr);
    buttons.at("resetHud")(nullptr);
    check(!takeMoveRequest() && stop() && start(folder) && current().hudX==-1 && current().hudY==-1,
          "HUD reset");
    check(!current().skillTree && !current().useStamina && current().fastMove==VK_RCONTROL,
          "reset changes only HUD placement");
    buttons.at("learn")(nullptr);
    check(stop() && !takeLearnRequest(),"unload clears pending events");
    for (Text bad : {"", "[]", "{", R"({"fastMove":17})", R"({"fastMove":65})",
                     R"({"grappleRoll":-1})", R"({"grappleFov":1.01})", R"({"grappleFov":"1"})",
                     R"({"targetIndicatorSize":2})", R"({"targetIndicatorSize":65})", R"({"targetIndicatorSize":4.5})",
                     R"({"ropeSag":-0.1})", R"({"ropeSag":2.1})", R"({"ropeSag":true})", R"({"actionSounds":0})",
                     R"({"crawlKey":17})", R"({"crawlKey":70.0})", R"({"crawl":1})",
                     R"({"chargeJump":"on"})", R"({"longJump":null})",
                     R"({"slide":1})", R"({"trickJump":"false"})",
                     R"({"dodgeKey":70})", R"({"dodgeKey":192.0})", R"({"breakfall":"false"})",
                     R"({"dodge":"off"})", R"({"vault":0})",
                     R"({"wallJump":"false"})", R"({"wallRun":1})", R"({"horizontalWallRun":0})",
                     R"({"dive":1})", R"({"skydive":0})", R"({"hideInBlock":1})",
                     R"({"hangOn":1})", R"({"climbUp":0})", R"({"castaway":1})", R"({"hangKey":2})",
                     R"({"hangDown":1})", R"({"poleClimb":null})", R"({"slideDown":"true"})",
                     R"({"damageWithoutGlove":1})",
                     R"({"menuKey":76})", R"({"menuKey":77})", R"({"menuKey":119})", R"({"menuKey":80})",
                     R"({"fastMove":162.0})", R"({"fastMove":4294967458})", R"({"enabled":"off"})",
                     R"({"hudX":0.4})", R"({"hudX":0,"hudY":2})", R"({"hudX":true,"hudY":0})"}) {
        storeText(file,bad);
        check(!start(folder) && readText(file)==bad,"invalid JSON or value preserved");
    }
    storeText(file,std::string(65537,' '));
    check(!start(folder) && fs::file_size(file)==65537,"size limit");
    fs::remove(file);
}
} // namespace
} // namespace parcool::settings

int main() {
    namespace fs=std::filesystem;
    auto folder=fs::temp_directory_path()/("parcool-settings-"+std::to_string(GetCurrentProcessId()));
    try {
        if (!fs::create_directory(folder)) return 2;
        parcool::settings::exercise(folder);
        if (!fs::remove(folder)) return 3;
        std::cout<<"PASS ParCool settings, 35 toggles, 5 bindings, 5 sliders, marker size, 3 buttons, persistence and invalid input\n";
        return 0;
    } catch (std::exception const& error) {
        std::cerr<<"FAIL "<<error.what()<<'\n';
        return 1;
    }
}
