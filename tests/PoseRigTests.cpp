#include "../src/PoseRig.h"
#include <cstdio>
#include <cstdlib>
#include <limits>

using namespace parcool::pose;
using namespace parcool::pose::rig;
int main() {
    int tests{};
    auto check = [&](bool ok) {
        ++tests;
        if (!ok) { std::printf("Pose rig check %d failed\n",tests); std::abort(); }
    };
    auto near = [](float a, float b) { return std::abs(a-b)<.001f; };
    std::array<Node,26> bones{};
    for (auto n : {17,22,26}) for (float armY : {-2.f,-2.5f}) {
        std::array<Raw, Size> const stock{{
            {0,-24,0},{0,12,0},{0,12,0},{},{-5,armY,0},{5,armY,0},
            {-1.9f,12,0},{1.9f,12,0},{-1,-7,n==17?1.f:0.f},{1,-7,n==17?1.f:0.f}}};
        for (unsigned i=0;i<Size;++i) bones[i]={names[i],parents[i],3,stock[i],{1,1,1}};
        auto list = std::span(bones).first(std::size_t(n));
        Layout map{};
        check(identify(list,3,map));
        CoverSocket hand;
        Vec scale{1.f,-.5f,0.f};
        hand.tuck(scale);
        hand.tuck(scale);
        check(scale.x==.0001f && scale.y==-.0001f && scale.z==0.f);
        scale.y=.7f;
        hand.restore(scale);
        check(scale.x==1.f && scale.y==.7f && scale.z==0.f);
        CapeMount cape;
        bones[10]={"cape",map[Torso],3,{0,0,3,0,0,0},{.0001f,.0001f,.0001f}};
        cape.find(list,map,3);
        check(cape.index==10);
        Raw flap{1,0,5,21,8,-4};
        auto pinned=cape.pin(flap);
        check(pinned==Raw{0,0,3,21,8,-4});
        check(cape.restore(pinned)==flap);
        pinned[1]=2;
        pinned[3]=32;
        pinned=cape.pin(pinned);
        pinned[2]=7;
        check(cape.restore(pinned)==Raw{1,2,7,32,8,-4});
        bones[10].parent=-2;
        cape.find(list,map,3);
        check(cape.index==10);
        bones[10].rest[2]=5;
        cape.find(list,map,3);
        check(cape.index==-1);
        bones[10].parent=map[Skull];
        cape.find(list,map,3);
        check(cape.index==-1);
        bones[10].parent=map[Torso];
        bones[10].hierarchy=4;
        cape.find(list,map,3);
        check(cape.index==-1);
        bones[10].hierarchy=3;
        bones[11]=bones[10];
        cape.find(list,map,3);
        check(cape.index==-1);
        bones[10]=bones[11]={};
        check(!identify(list,4,map));
        check(!identify(list.first(16),3,map));
        bones[Head+2].parent=Root;
        check(!identify(list,3,map));
        bones[Skull].parent=Torso;
        bones[Skull].name="HEAD";
        check(identify(list,3,map));
        bones[LegR].scale={.0001f,.0001f,.0001f};
        check(!identify(list,3,map));
        bones[LegR].scale={1,1,1};
        bones[Torso].rest[1]=std::numeric_limits<float>::quiet_NaN();
        check(!identify(list,3,map));
        bones[Torso].rest[1]=12;
        bones[10].name="waist";
        check(!identify(list,3,map));
        bones[10]={};
        Channels rest{},live{},out{};
        std::copy_n(stock.begin(),written,rest.begin());
        live=rest;
        live[Root][3]=90;
        live[ArmR][3]=50;
        Sample swim{};
        swim.parts[Body].translation.y=-.6f;
        swim.parts[Body].rotation=pitch(radians(-90));
        swim.parts[RightArm].translation.y=.1f;
        check(!solve(swim,rest,live,out));
        swim.blend=1.f;
        check(!solve(swim,rest,live,out));
        swim.applyBody=true;
        check(solve(swim,rest,live,out));
        check(near(out[Root][3],90)); // No duplicate stock swimming pitch.
        check(near(out[Root][1],-19.2f));
        check(near(out[Root][2],14.4f));
        check(near(out[ArmR][1],armY+1.6f));
        check(near(out[ArmR][3],0));
        swim.blend=.5f;
        check(solve(swim,rest,live,out));
        check(near(out[ArmR][3],25));
        swim.parts[Head].translation.z=std::numeric_limits<float>::infinity();
        check(!solve(swim,rest,live,out));
    }
    std::printf("PASS %d stock skeleton checks\n",tests);
}
