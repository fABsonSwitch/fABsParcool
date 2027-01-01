#include "../src/PoseGrapple.h"
#include <cassert>
#include <cstdio>

int main(){
    using namespace parcool::pose;
    GrappleBlend g;
    parcool::hook::Swing s{true,true,{0,0,-1},{}};
    assert(!g.visible());
    g.update(s);
    assert(g.sample({}).blend==0);
    for(int i=0;i<6;++i)g.update(s);
    auto forward=g.sample({});
    assert(forward.blend==1 && forward.applyBody);
    assert(std::abs(forward.parts[Body].rotation.w-1.f)<1.e-6f);
    assert(forward.parts[RightArm].rotation.y>0 && forward.parts[LeftArm].rotation.y<0);
    s.acceleration={0,0,.08};
    g.update(s);
    assert(std::abs(g.angle+std::numbers::pi_v<float>/8)<1.e-6f);
    for(int i=-180;i<=180;++i) {
        float a=radians(float(i));
        s.direction={0.,std::sin(a),-std::cos(a)};
        g.update(s);
        auto sample=g.sample({.5f,float(i)});
        for(auto const& part:sample.parts){
            auto q=part.rotation;
            assert(std::abs(q.w*q.w+q.x*q.x+q.y*q.y+q.z*q.z-1.f)<1.e-5f);
        }
    }
    View view{};
    view.firstPerson=true;
    assert(!g.sample(view).applyBody);
    for(int i=0;i<=6;++i)g.update({});
    assert(!g.visible());
    std::puts("Grapple torso, counter-rotation, arms, six-tick blend and 361 orientations passed");
}
