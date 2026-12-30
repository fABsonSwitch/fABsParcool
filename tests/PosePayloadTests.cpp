#include "../src/PosePayload.h"

#include <cstdio>
#include <cstdlib>
#include <limits>

using namespace parcool::pose;
static int checks{};
static void check(bool ok, int line) {
    ++checks;
    if (!ok) { std::printf("Body sample failed at line %d\n",line); std::exit(1); }
}
#define CHECK(...) check((__VA_ARGS__), __LINE__)

int main() {
    using Flat=std::array<float,PARCOOL_BODY_FLOATS>;
    Flat rest{},live{};
    rig::Channels anchors{},source{},expected{};
    for (unsigned i=0;i<live.size();++i) {
        rest[i]=anchors[i/6][i%6]=float(i%3);
        live[i]=source[i/6][i%6]=float(i)-20.f;
    }
    Sample sample{{},1.f,true};
    sample.parts[Body].rotation=pitch(.8f);
    sample.parts[Head].translation={.12f,-.2f,.25f};
    sample.parts[LeftLeg].rotation=pitch(-1.1f);
    auto const original=live;
    CHECK(!payload({},rest.data(),live.data(),48));
    CHECK(!payload(sample,rest.data(),live.data(),47));
    CHECK(!payload(sample,rest.data(),live.data(),49));
    CHECK(!payload(sample,live.data(),live.data(),48));
    CHECK(!payload(sample,nullptr,live.data(),48));
    CHECK(!payload(sample,rest.data(),nullptr,48));
    CHECK(live==original);
    auto invalid=sample;
    invalid.parts[LeftLeg].translation.z=10000.f;
    CHECK(!payload(invalid,rest.data(),live.data(),48));
    CHECK(live==original);
    auto bad=rest;
    bad.back()=std::numeric_limits<float>::quiet_NaN();
    CHECK(!payload(sample,bad.data(),live.data(),48));
    CHECK(live==original);
    for (float blend : {.05f,.5f,1.f}) {
        live=original;
        sample.blend=blend;
        CHECK(rig::solve(sample,anchors,source,expected));
        CHECK(payload(sample,rest.data(),live.data(),48));
        for (unsigned i=0;i<live.size();++i) CHECK(live[i]==expected[i/6][i%6]);
    }
    std::printf("PASS %d body payload checks\n",checks);
}
