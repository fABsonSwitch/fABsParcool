#include "../src/HudLayout.h"
#include <cstdlib>
#include <iostream>
using namespace parcool::hud;
int main() {
    static_assert(gameplayLayer(true,false,false) && gameplayLayer(true,true,false));
    static_assert(gameplayLayer(false,false,false) && !gameplayLayer(false,true,false));
    static_assert(!gameplayLayer(true,false,true) && !gameplayLayer(true,true,true));
    static_assert(!gameplayLayer(false,false,true) && !gameplayLayer(false,true,true));
    int count=0;
    for(int w: {160,320,640,645,960,1720,1920,3440}) for(int h: {125,180,360,480,696,1080,1440}) {
        Position p{};
        if(Position{0,0}.top(h)!=h-10 || Position{1,1}.top(h)!=1) return 3;
        if(p.left(w)!=std::min(w-81,w/2+10)||p.top(h)!=h-52) return 1;
        for(int i=-2;i<=102;i++)for(int j=-2;j<=102;j++){
            int x=i*w/100,y=j*h/100;
            p.place(float(x),float(y),w,h);
            if(p.left(w)!=std::clamp(x,0,w-81)||p.top(h)!=std::clamp(y,1,h-10)) return 2;
            if(p.left(240)+81>240||p.top(128)<1||p.top(128)+10>128)return 3;
            ++count;
        }
    }
    std::cout<<count<<" positions passed across 56 window sizes\n";
}
