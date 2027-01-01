#pragma once
#include <algorithm>
#include <cmath>

namespace parcool::hud {
// Bedrock can render the HUD under an open skill or configuration screen.
// A passive overlay that leaves gameplay input active should not hide it.
constexpr bool gameplayLayer(bool input,bool covered,bool modal) noexcept {return !modal && (input || !covered);}

struct Position {
    float x{-1},y{-1};
    static constexpr int width=81, height=9;
    int left(int w) const noexcept {
        int range=std::max(0,w-width);
        return x<0 ? std::clamp(w/2+10,0,range) : std::clamp(int(std::lround(x*range)),0,range);
    }
    int top(int h) const noexcept {
        int range=std::max(0,h-height-2);
        // Keep a two-pixel gap even during a one-pixel downward bounce.
        return y<0 ? std::clamp(h-52,1,range+1) : 1+range-std::clamp(int(std::lround(y*range)),0,range);
    }
    void place(float px,float py,int w,int h) noexcept {
        x=std::clamp(px/std::max(1,w-width),0.f,1.f);
        y=1.f-std::clamp((py-1.f)/std::max(1,h-height-2),0.f,1.f);
    }
};
struct Rect {
    int x,y,w,h;
    bool hit(float a,float b) const noexcept {return a>=x && a<x+w && b>=y && b<y+h;}
};
} // namespace parcool::hud
