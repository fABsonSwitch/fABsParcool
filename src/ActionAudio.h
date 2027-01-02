#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace parcool::audio {
// DiveSoundInstance reads displacement over the last tick. The first
// inactive tick arms the fade, then ActionLoopSoundInstance fades six times.
struct DiveLoop {
    float volume{};
    int fading{-1};
    bool active{};

    bool tick(bool enabled,bool diving,std::array<double,3> const& delta) noexcept {
        if(enabled && diving){
            double const v2=delta[0]*delta[0]+delta[1]*delta[1]+delta[2]*delta[2];
            volume=std::isfinite(v2) && v2>=1e-7 ? float(std::min(v2/3.,1.)) : 0.f;
            fading=-1;
            active=true;
        }else if(!enabled || fading>=6){
            *this={};
        }else if(active && ++fading>0)volume*=.9f;
        return active;
    }
};
struct Cue {
    char const* event{};
    float volume{1.f},pitch{1.f};
};
// One flag per action, set only on the tick it starts.
struct Starts {
    bool dodge{},vault{},longJump{},wallJump{},wallRun{},chargeJump{};
    bool hangOn{},hangDown{},climbUp{},breakfall{},perfect{};
    float fallDistance{};
};
struct Cues {
    std::array<Cue,10> items{};
    std::size_t count{};
    void add(bool started,char const* event,float volume=1.f) noexcept {
        if(started && volume>0.f && count<items.size())items[count++]={event,volume,1.f};
    }
    Cue const* begin() const noexcept {return items.data();}
    Cue const* end() const noexcept {return items.data()+count;}
};
// Breakfall.onStartInClient: silent up to three blocks, full volume from ten.
inline float landingVolume(float distance) noexcept {
    return std::clamp((distance-3.f)/7.f,0.f,1.f);
}
// The onStartInClient sounds of ParCool 4.0.2.0. Each plays once per start.
// A perfect landing always plays at full volume. Its event holds the anvil gain.
inline Cues starts(Starts const& s,bool enabled) noexcept {
    Cues out;
    if(!enabled)return out;
    out.add(s.dodge,"parcool.action.dodge");
    out.add(s.vault,"parcool.action.vault");
    out.add(s.longJump,"parcool.action.long_jump");
    out.add(s.wallJump,"parcool.action.wall_jump");
    out.add(s.wallRun,"parcool.action.wall_run");
    out.add(s.chargeJump,"parcool.action.charge_jump");
    out.add(s.hangOn,"parcool.action.hang_on");
    out.add(s.hangDown,"parcool.action.hang_down");
    out.add(s.climbUp,"parcool.action.climb_up");
    out.add(s.breakfall && !s.perfect,"parcool.action.breakfall",landingVolume(s.fallDistance));
    out.add(s.breakfall && s.perfect,"parcool.action.breakfall.perfect");
    return out;
}
} // namespace parcool::audio
