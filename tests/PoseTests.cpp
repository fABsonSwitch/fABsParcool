#include "../src/Pose.h"
#ifdef PARCOOL_POSE_REFERENCE
#include "../build/pose/PoseData.h"
#include <fstream>
#endif

#include <cstdio>
#include <cstdlib>
#include <limits>

using namespace parcool::pose;
static int checks;
static void check(bool ok, int line) {
    ++checks;
    if (!ok) {
        std::printf("Pose failure at line %d\n", line);
        std::exit(1);
    }
}
#define CHECK(...) check((__VA_ARGS__), __LINE__)
static bool near(float x, float y) { return std::abs(x-y) < 1.e-5f; }

#ifdef PARCOOL_POSE_REFERENCE
static void verify(char const* path) {
    std::ifstream in(path);
    CHECK(in.good());
    Clip const* clips[]{&data::fast_run, &data::fast_swim, &data::fast_swim_legs};
    unsigned n{}, track{}, step{}, bone{};
    float error{};
    while (in >> track >> step >> bone) {
        CHECK(track < 3 && step <= 384 && bone < Count);
        auto part = channel(*clips[track],static_cast<Bone>(bone),float(step)/32.f);
        auto const t = part.translation;
        auto const q = part.rotation;
        for (auto v : {t.x,t.y,t.z,q.w,q.x,q.y,q.z}) {
            float reference{};
            CHECK(bool(in >> reference));
            error = (std::max)(error, std::abs(v-reference));
            CHECK(near(v,reference));
            ++n;
        }
    }
    CHECK(in.eof() && n == 3 * 385 * Count * 7);
    std::printf("Verified %u channel values and defaults, max absolute error %.9g\n",n,error);
}
#endif

int main(int argc, char** argv) {
#ifdef PARCOOL_POSE_REFERENCE
    CHECK(argc == 2);
    verify(argv[1]);
    Clips const clips{data::fast_run,data::fast_swim,data::fast_swim_legs};
#else
    (void)argc; (void)argv;
    Clip neutral{};
    Clips const clips{neutral,neutral,neutral};
#endif
    Clock run{};
    CHECK(!sample(clips,run,{}).blend);
    run.start(Action::FastRun);
    run.advance(true, {0,8,0}, .1f);
    CHECK(near(run.primary.current,0));
    run.advance(true, {9,0,0}, .1f);
    CHECK(near(run.primary.current,4.f*.1f/(1.f-.91f*.6f)));
    for (int i = 0; i < 3; ++i) run.advance(true,{},.1f);
    CHECK(near(run.weight(0,false),.5f));
    CHECK(near(run.weight(0,true),.05f));
    for (int i = 0; i < 5; ++i) run.advance(true,{},.1f);
    auto world = sample(clips,run,{});
    CHECK(world.applyBody && world.blend == 1.f);
    auto fp = sample(clips,run,{.firstPerson=true});
    CHECK(!fp.applyBody && near(fp.blend,.1f));
    CHECK(!sample(clips,run,{.firstPerson=true,.fpvEnabled=false}).blend);
    CHECK(!sample(clips,run,{.passenger=true}).blend);
    CHECK(!sample(clips,run,{.fallFlying=true}).blend);
    CHECK(!sample(clips,run,{.animationEnabled=false}).blend);
    auto turned = sample(clips,run,{.bodyYaw=179,.headYaw=-179});
    CHECK(near(turned.parts[Head].rotation.y,world.parts[Head].rotation.w*std::sin(radians(-1))));
    for (int i = 0; i < 5; ++i) run.advance(false,{},.1f);
    CHECK(near(run.weight(0,false),.5f));
    for (int i = 0; i < 5; ++i) run.advance(false,{},.1f);
    CHECK(run.action == Action::None);

    Phase edge{11,11};
    edge.advance(2,12);
    CHECK(near(edge.at(.25f,12),11.5f));
    CHECK(near(edge.at(.5f,12),0));
    CHECK(near(edge.at(.75f,12),.5f));
    Clock swim{};
    swim.start(Action::FastSwim);
    swim.advance(true,{0,.5f,0},.1f);
    CHECK(near(swim.primary.current,1.f) && near(swim.kicks.current,3.05f));
    for (int i = 0; i < 5; ++i) swim.advance(true,{},.1f);
    CHECK(near(swim.weight(0,true),1));
    swim.primary = {}; swim.kicks = {};
    auto result = sample(clips,swim,{.pitchDegrees=30,.swimAmount=1,.swimmable=true});
    CHECK(near(result.parts[Body].translation.y,-.6f));
#ifdef PARCOOL_POSE_REFERENCE
    CHECK(near(result.parts[Body].rotation.x,std::sin(radians(-60))));
    CHECK(near(result.parts[Body].rotation.w,.5f));
    CHECK(near(result.parts[RightArm].translation.y,.1f));
#else
    CHECK(near(result.parts[Body].rotation.x,std::sin(radians(-15))));
#endif
    swim.advance(true,{0,std::numeric_limits<float>::quiet_NaN(),0},.1f);
    CHECK(swim.action == Action::None);
    std::printf("PASS %d pose checks\n",checks);
}
