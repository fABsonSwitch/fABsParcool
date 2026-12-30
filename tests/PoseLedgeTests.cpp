#include "../src/PoseJumps.h"
#ifdef PARCOOL_POSE_REFERENCE
#include "../build/pose/PoseData.h"
#endif
#include <cstdio>
#include <cstdlib>
#include <limits>

using namespace parcool::pose;
static int checks{};
static void check(bool condition,int line) {
    ++checks;
    if (!condition) { std::printf("Ledge pose failed at %d\n",line); std::exit(1); }
}
#define CHECK(...) check((__VA_ARGS__),__LINE__)
static bool near(float a,float b) { return std::abs(a-b)<1.e-5f; }

int main() {
    JumpStack stack;
    JumpClips clips{};
    std::array<Keys,61> movement{};
    std::array<Keys,3> side{},back{};
    for (auto& row:movement) {
        row[RightArm].translation={1,1,0};
        row[LeftArm].translation={2,2,0};
    }
    for (auto& row:side) row[Head].translation.x=3.f;
    for (auto& row:back) row[Head].translation.y=4.f;
    clips[unsigned(Jump::Hang)]=movement;
    clips[unsigned(Jump::HangSide)]=side;
    clips[unsigned(Jump::HangBack)]=back;
    parcool::render::Jumps input{.horizontalDistance=.25f,.hanging=true,.ledgeDx=.25f};
    stack.step(false,input,0);
    CHECK(stack.count==1 && stack.tracks[0].action==Jump::Hang);
    CHECK(near(stack.tracks[0].weight(0),0.f));
    CHECK(near(stack.hang.now.movementLeft,.2f));
    for (int i=1;i<=12;++i) {
        stack.step(false,input,0);
        CHECK(near(stack.tracks[0].previous,Phase::wrap(float(i-1)*2.75f,30)));
    }
    auto pose=[&](float partial=1.f) {return stack.compose({},clips,{.partial=partial});};
    CHECK(near(pose().parts[RightArm].translation.x,-2.f));
    input.ledgeDx=0;
    input.ledgeLook=-135;
    stack.step(false,input,0);
    CHECK(near(pose().parts[Head].translation.x,0.f));
    CHECK(near(stack.hang.now.movementLeft,1.f));
    input.fullWall=true;
    stack.step(false,input,0);
    // The source threshold is .7071, slightly below cos(45 degrees).
    auto const backWeight=(std::sqrt(.5f)-.7071f)/(1.f-.7071f);
    CHECK(near(pose(.5f).parts[Head].translation.x,1.5f*(1.f-.5f*backWeight)));
    CHECK(near(pose().parts[Head].translation.x,3.f*(1.f-backWeight)));
    input.ledgeLook=135;
    stack.step(false,input,0);
    CHECK(near(pose().parts[Head].translation.x,-3.f*(1.f-backWeight)));
    input.ledgeLook=180;
    stack.step(false,input,0);
    CHECK(near(pose().parts[Head].translation.y,4.f));
    input.ledgeYaw=90.f;
    stack.step(false,input,0);
    CHECK(near(stack.hang.direction(.5f),45.f));
    CHECK(near(stack.hang.direction(.25f),18.434948f));
    stack.step(false,{},0);
    CHECK(stack.count==1 && stack.tracks[0].release==1);
    for (int i=1;i<5;++i) stack.step(false,{},0);
    CHECK(!stack.count);
    stack.step(false,{.hanging=true,.ledgeYaw=std::numeric_limits<float>::quiet_NaN()},0);
    CHECK(!stack.count);

    for (int i=0;i<17;++i) stack.step(true,{.climbing=true,.ledgeYaw=90},0);
    CHECK(stack.count==1 && stack.tracks[0].action==Jump::Climb);
    CHECK(near(stack.tracks[0].current,30));
    clips[unsigned(Jump::Climb)]=movement;
    CHECK(near(pose().parts[Body].rotation.y,-std::sqrt(.5f)));
    for (int i=0;i<5;++i) stack.step(true,{},0);
    CHECK(!stack.count);
    stack.step(false,{.climbing=true,.climbJump=true},0);
    for (int i=1;i<22;++i) {
        stack.step(true,{.climbing=i<10},0);
        CHECK(stack.count==1 && stack.tracks[0].action==Jump::ClimbJump);
        CHECK(near(stack.tracks[0].current,(std::min)(28.f,float(i)*1.5f)));
    }
    stack.step(true,{},0);
    CHECK(!stack.count);
    stack.step(false,{.castaway=true},0);
    for (int i=1;i<14;++i) {
        stack.step(true,{},0);
        CHECK(stack.count==1 && stack.tracks[0].action==Jump::Castaway);
        CHECK(near(stack.tracks[0].current,(std::min)(12.f,float(i))));
    }
    stack.step(true,{},0);
    CHECK(!stack.count);
#ifdef PARCOOL_POSE_REFERENCE
    clips[unsigned(Jump::Hang)]=data::hang_moving_right;
    clips[unsigned(Jump::HangSide)]=data::hang_left_to_wall;
    clips[unsigned(Jump::HangBack)]=data::hang_back_to_wall;
    clips[unsigned(Jump::Climb)]=data::climb_up;
    clips[unsigned(Jump::ClimbJump)]=data::climb_up_jump;
    clips[unsigned(Jump::Castaway)]=data::castaway;
    for (auto id : {Jump::Hang,Jump::Climb,Jump::ClimbJump,Jump::Castaway}) {
        JumpTrack track{id};
        auto spec=track.rule();
        for (int i=0;i<=int(spec.maximum)*32;++i) {
            track.current=track.previous=float(i)/32;
            for (auto const& part:track.sample(clips,{}).parts) {
                auto v=part.translation;
                auto q=part.rotation;
                CHECK(std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z));
                CHECK(near(q.w*q.w+q.x*q.x+q.y*q.y+q.z*q.z,1.f));
            }
        }
    }
#endif
    std::printf("PASS %d ledge pose checks\n",checks);
}
