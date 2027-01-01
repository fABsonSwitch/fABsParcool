#include "../src/GrappleAudio.h"
#include <fstream>
#include <iostream>
#include <string_view>

int main(){
    using namespace parcool::grapple;
    using enum Phase;
    std::ifstream input("build/motion/audio.txt");
    for(int i=0;i<481;++i){
        Point v{};
        float volume,pitch;
        if(!(input>>v[0]>>v[1]>>v[2]>>volume>>pitch))return 1;
        auto w=wind(Attached,v,true);
        if(!(std::abs(volume-w.volume)<1e-6f && std::abs(pitch-w.pitch)<1e-6f))return 2;
        if(wind(Attached,v,false).volume || wind(Flying,v,true).volume ||
           wind(Retracting,v,true).volume || wind(Idle,v,true).volume)return 3;
    }
    auto check=[](Phase from, Phase to, std::string_view name){
        auto cue=transition(from,to,true);
        return !transition(from,to,false).event && !transition(to,to,true).event &&
               (name.empty()? !cue.event : cue.event && name==cue.event);
    };
    if(!check(Idle,Flying,"parcool.grapple.shot") || !check(Flying,Attached,"parcool.grapple.attach") ||
       !check(Attached,Idle,"parcool.grapple.detach") || !check(Flying,Retracting,"") ||
       !check(Retracting,Idle,"parcool.grapple.cancel"))return 4;
    std::cout<<"PASS 481 swing sound samples, muted and detached wind, catch, detach and miss cues\n";
}
