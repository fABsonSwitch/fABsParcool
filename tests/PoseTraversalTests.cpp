#include "../src/PoseJumps.h"
#ifdef PARCOOL_POSE_REFERENCE
#include "../build/pose/PoseData.h"
#include <fstream>
#endif
#include <cstdio>
#include <cstdlib>

using namespace parcool::pose;
using D=parcool::Dodge::Animation;
using V=parcool::Vault::Type;
static int checks{};
static void check(bool ok, int line) {
    ++checks;
    if (!ok) { std::printf("Traversal failure at line %d\n",line); std::exit(1); }
}
#define CHECK(...) check((__VA_ARGS__), __LINE__)
static bool near(float a,float b) {return std::abs(a-b)<.00001f;}

#ifdef PARCOOL_POSE_REFERENCE
static void verify(char const* path) {
    std::array<std::span<Keys const>,12> clips{
        data::slide,data::kong_vault,data::dash_vault,data::speed_vault,data::reverse_vault,
        data::dodge_front,data::dodge_back,data::dodge_side,
        data::wall_jump,data::wall_run,data::roll,data::tap};
    std::ifstream in(path);
    unsigned clip{},time{},part{},seen{};
    float error{};
    while (in>>clip>>time>>part) {
        CHECK(clip<clips.size() && time<=32*(clips[clip].size()-1) && part<Count);
        auto p=channel(clips[clip],Bone(part),float(time)/32.f);
        auto t=p.translation;
        auto q=p.rotation;
        for (float v : {t.x,t.y,t.z,q.w,q.x,q.y,q.z}) {
            float ref{};
            CHECK(bool(in>>ref));
            error=(std::max)(error,std::abs(v-ref));
            CHECK(near(v,ref));
            ++seen;
        }
    }
    CHECK(in.eof() && seen==((8+15+15+15+15+20+20+25+15+15+10+10)*32+12)*Count*7);
    std::printf("Verified %u traversal channel values, max error %.9g\n",seen,error);
}
#endif
int main(int argc,char** argv) {
#ifdef PARCOOL_POSE_REFERENCE
    CHECK(argc==2);
    verify(argv[1]);
#else
    (void)argc; (void)argv;
#endif
    JumpStack stack;
    stack.step(false,{.longJump=true},0);
    stack.step(true,{.slide=true,.slideYaw=90.f},0,true);
    CHECK(stack.count==1 && stack.tracks[0].action==Jump::Slide);
    CHECK(near(stack.tracks[0].weight(0),0));
    JumpClips clips{};
    std::array<Keys,17> loop{};
    for (unsigned i=0;i<loop.size();++i) loop[i][Head].translation.y=float(i)*.5f;
    clips[unsigned(Jump::Slide)]=loop;
    for (int i=1;i<=19;++i) {
        stack.step(true,{.slide=true,.slideYaw=-40.f},0,true);
        CHECK(stack.count==1 && near(stack.tracks[0].facing,90.f));
        auto p=stack.compose({},clips,{.partial=.5f});
        CHECK(near(p.parts[Head].translation.y,Phase::wrap((float(i)-.5f)*1.75f,8.f)));
        CHECK(near(p.parts[Body].rotation.y,-std::sqrt(.5f)));
        if (i>=6) CHECK(near(p.blend,1.f));
    }
    for (int i=1;i<=8;++i) {
        stack.step(true,{},0,true);
        CHECK(stack.count==(i<8?1u:0u));
    }
    for (auto side : {V::Forward,V::Left,V::Right}) for (unsigned choice : {0u,1u}) {
        stack.step(true,{.vault=side},choice);
        CHECK(stack.count==1);
        auto expected=side==V::Forward ? (choice?Jump::Dash:Jump::Kong) : (choice?Jump::Reverse:Jump::Speed);
        CHECK(stack.tracks[0].action==expected && stack.tracks[0].mirror==(side==V::Right));
        CHECK(near(stack.tracks[0].weight(0),1.f));
        int const duration=expected==Jump::Kong ? 13 : 15;
        for (int i=1;i<=duration;++i) {
            stack.step(true,{},0);
            CHECK(stack.count==(i<duration?1u:0u));
        }
    }
    for (auto d:{D::Left,D::Right,D::Back,D::Front}) {
        stack.step(true,{.dodge=d,.dodgeYaw=45.f},0);
        CHECK(stack.count==1 && stack.tracks[0].mirror==(d==D::Left));
        CHECK(stack.tracks[0].action==(d==D::Back?Jump::DodgeBack:d==D::Front?Jump::DodgeFront:Jump::DodgeSide));
        int const duration=d==D::Back?17:16;
        for (int i=1;i<=duration;++i) {
            stack.step(true,{},0);
            CHECK(stack.count==(i<duration?1u:0u));
            if (stack.count) CHECK(near(stack.tracks[0].facing,45.f));
        }
    }
    stack.step(true,{.vault=V::Left},0);
    stack.step(true,{.vault=V::Right},1);
    CHECK(stack.count==1 && stack.tracks[0].action==Jump::Reverse && stack.tracks[0].mirror);
    stack.step(true,{.dodge=D::Back},0,true);
    CHECK(!stack.count);
    stack.step(true,{.wallMirror=true,.roll=true},0);
    CHECK(!stack.count);
    for (auto action : {Jump::WallJump,Jump::WallRun,Jump::Roll,Jump::Tap}) {
        stack.step(false,{.wallJump=action==Jump::WallJump,.wallMirror=true,
                          .wallRun=action==Jump::WallRun,.breakfall=action==Jump::Roll || action==Jump::Tap,
                          .roll=action==Jump::Roll},0);
        CHECK(stack.count==1 && stack.tracks[0].action==action);
        auto const& track=stack.tracks[0];
        CHECK(track.mirror==(action==Jump::WallJump));
        CHECK(near(track.weight(0),action==Jump::Tap?1.f:0.f));
        auto duration=action==Jump::WallJump || action==Jump::Tap ? 13 : 12;
        for (int i=1;i<duration;++i) {
            stack.step(true,{},0);
            CHECK(stack.count==1 && track.release<0);
            if (i==2) CHECK(near(track.current,action==Jump::WallJump?2.4f:action==Jump::WallRun?2.5f:2.f));
            if (i>=10 && (action==Jump::Roll || action==Jump::Tap)) CHECK(near(track.current,10.f));
        }
        stack.step(true,{},0);
        CHECK(!stack.count);
    }
    clips[unsigned(Jump::Tap)]=loop;
    stack.step(true,{.breakfall=true},0);
    auto tap=stack.compose({},clips,{.bodyYaw=90.f,.headYaw=0.f,.pitchDegrees=0.f});
    CHECK(near(tap.parts[Head].rotation.y,std::sqrt(.5f)));
    CHECK(near(tap.parts[Body].rotation.y,0.f));
    std::printf("PASS %d traversal pose checks\n",checks);
}
