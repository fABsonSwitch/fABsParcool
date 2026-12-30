#include "../src/PoseJumps.h"
#ifdef PARCOOL_POSE_REFERENCE
#include "../build/pose/PoseData.h"
#include <fstream>
#endif
#include <cstdio>
#include <cstdlib>

using namespace parcool::pose;
using Type = parcool::TrickJump::Type;
static int checks{};
static void check(bool ok, int line) {
    ++checks;
    if (!ok) { std::printf("Jump pose failure at line %d\n",line); std::exit(1); }
}
#define CHECK(...) check((__VA_ARGS__), __LINE__)
static bool near(float a,float b) { return std::abs(a-b)<.00001f; }

#ifdef PARCOOL_POSE_REFERENCE
static void verify(char const* path) {
    JumpClips clips{data::back_flip,data::front_flip,data::side_flip,data::stride,
                    data::jump_charging,data::charge_jump,data::long_jump};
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
    CHECK(in.eof() && seen==((14+15+12+13+10+13+30)*32+7)*Count*7);
    std::printf("Verified %u jump channel values, max error %.9g\n",seen,error);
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
    stack.step(false,{},0);
    CHECK(stack.count==0);
    for (unsigned i=0;i<4;++i) {
        stack.step(false,{.trick=Type::Forward},i);
        CHECK(stack.count==1 && stack.tracks[0].action==(i<2 ? Jump::Front : Jump::Side));
        CHECK(stack.tracks[0].mirror==(i==3));
    }
    stack={};
    stack.step(false,{.trick=Type::Forward},0);
    CHECK(!stack.tracks[0].weight(0));
    stack.step(false,{},0);
    CHECK(near(stack.tracks[0].current,1.071f) && near(stack.tracks[0].weight(0),.5f));
    stack.step(false,{},0);
    CHECK(stack.tracks[0].weight(0)==1.f);
    stack.step(true,{},0);
    CHECK(near(stack.tracks[0].weight(0),.875f));
    for (unsigned k=0;k<3;++k) stack.step(false,{},0);
    CHECK(stack.count==0);
    stack.step(false,{.trick=Type::Back},0);
    for (unsigned k=0;k<13;++k) stack.step(false,{},0);
    CHECK(near(stack.tracks[0].weight(0),.5f));
    for (unsigned k=0;k<3;++k) stack.step(false,{},0);
    CHECK(!stack.count);
    stack.step(true,{.charging=true,.oldCharge=.1f,.charge=.3f},0);
    CHECK(stack.count==1 && stack.tracks[0].action==Jump::Charging);
    CHECK(near(stack.tracks[0].previous,1) && near(stack.tracks[0].current,3));
    for (unsigned k=0;k<5;++k) stack.step(true,{},0);
    CHECK(!stack.count);
    stack.step(true,{.charging=true},0);
    stack.step(false,{.chargeJump=true},0);
    CHECK(stack.count==2 && stack.tracks[1].action==Jump::Launch);
    for (unsigned k=0;k<14;++k) stack.step(true,{},0);
    CHECK(stack.count==1 && near(stack.tracks[0].current,13));
    stack.step(true,{},0);
    CHECK(!stack.count);
    stack.step(false,{.longJump=true},0);
    for (unsigned k=0;k<21;++k) stack.step(false,{},0);
    CHECK(near(stack.tracks[0].current,30));
    for (unsigned k=0;k<5;++k) stack.step(false,{},0);
    CHECK(!stack.count);
    stack.step(false,{.trick=Type::Stride,.strideMirror=true},0);
    for (unsigned k=0;k<3;++k) stack.step(false,{},0);
    std::array<Keys,27> keys{};
    for(auto& k:keys) k[LeftArm]={{1,2,3},{.5f,.5f,.5f,.5f}};
    JumpClips clips{};
    clips[unsigned(Jump::Stride)]=keys;
    auto row=stack.compose({},clips,{});
    auto p=row.parts[RightArm];
    CHECK(near(p.translation.x,-1) && near(p.translation.y,2));
    CHECK(near(p.rotation.w,.5f) && near(p.rotation.x,.5f));
    CHECK(near(p.rotation.y,-.5f) && near(p.rotation.z,-.5f));
    CHECK(row.applyBody && near(row.blend,1));
    CHECK(!stack.compose({},clips,{.fallFlying=true}).applyBody);
    CHECK(!stack.compose({},clips,{.firstPerson=true}).applyBody);
    std::printf("PASS %d jump pose checks\n",checks);
}
