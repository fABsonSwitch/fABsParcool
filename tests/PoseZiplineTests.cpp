#include "../src/PoseZipline.h"
#include "../build/pose/PoseData.h"
#include <cassert>
#include <cstdio>

using namespace parcool::pose;
int main() {
    auto const& arms=data::ride_zipline_arms.front();
    assert(arms[RightArm].translation.x==-.042f && arms[LeftArm].translation.x==.042f);
    assert(arms[RightArm].translation.y==.208f && arms[LeftArm].translation.y==.208f);
    ZiplineBlend blend;
    parcool::render::Jumps input{};
    View view{};
    assert(!blend.visible());
    input.riding=true;
    input.cableAxis={0,0,1};
    input.rideAngle=.3f;
    for(int i=0;i<7;++i) {
        blend.update(input);
        assert(std::abs(blend.sample(view,arms).blend-ease(i/6.f))<1.e-6);
    }
    view.partial=.5f;
    for(int i=-180;i<=180;++i) {
        view.bodyYaw=float(i);
        auto pose=blend.sample(view,arms);
        assert(pose.blend==1.f && pose.applyBody);
        for(auto const& part:pose.parts) {
            auto q=part.rotation;
            assert(std::abs(q.w*q.w+q.x*q.x+q.y*q.y+q.z*q.z-1.f)<1.e-5);
        }
        auto q=pose.parts[Body].rotation;
        assert(std::abs(q.x-std::sin(.15f)*std::cos(radians(float(i))))<1.e-5);
        assert(std::abs(pose.parts[Head].rotation.w-std::cos(.075f))<1.e-5);
        assert(pose.parts[LeftArm].rotation.y==-pose.parts[RightArm].rotation.y);
    }
    view.firstPerson=true;
    assert(blend.sample(view,arms).blend==0.f);
    view.firstPerson=false;
    input.riding=false;
    for(int i=0;i<=6;++i) {
        blend.update(input);
        assert(std::abs(blend.sample(view,arms).blend-ease(1.f-(i+.5f)/6.f))<1.e-6);
    }
    assert(!blend.visible());
    std::puts("Zipline pose: source grip, 361 orientations, head compensation, perspective and six-tick fades passed.");
}
