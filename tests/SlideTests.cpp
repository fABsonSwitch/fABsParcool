#include "../src/Slide.h"
#include "../src/TravelStep.h"
#include "../src/SuperSprint.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>

namespace {
using namespace parcool;

void check(bool passed, int line) {
    if (passed) return;
    std::fprintf(stderr, "Slide check failed at line %d\n", line);
    std::exit(EXIT_FAILURE);
}
#define CHECK(condition) check((condition), __LINE__)

void testJavaGrid() {
    // ParCool 4.0.2.0 Slide.canStart(RequestContext) with the original
    // EntityUtil and velocity supplier. Yaw and speed change after start.
    struct Speed {
        float  player;
        double initial;
    };
    constexpr Speed speeds[] = {
        {0,     0                 },
        {.1f,   .27533041313290596},
        {.13f,  .3579295054078102 },
        {.15f,  .4129956290125847 },
        {.156f, .42951542884111404},
        {.21f,  .5781938508152962 }
    };
    struct Direction {
        float  yaw;
        double x, z;
    };
    constexpr Direction directions[] = {
        {0,    0,                  1                 },
        {45,   -.7071067811865475, .7071067811865476 },
        {90,   -1,                 0                 },
        {145,  -.5735764363510459, -.8191520442889919},
        {-90,  1,                  0                 },
        {-179, .01745240643728344, -.9998476951563913}
    };
    Motion motion;
    int    samples = 0;
    for (auto speed : speeds) {
        for (auto direction : directions) {
            Slide slide;
            slide.step({}, motion, false, false, 0, 0);
            slide.step({}, motion, false, false, 0, 0);
            for (int tick = 0; tick <= 20; ++tick) {
                slide.step(
                    {},
                    motion,
                    true,
                    tick == 0,
                    tick == 0 ? direction.yaw : 176.f,
                    tick == 0 ? speed.player : .03f
                );
                CHECK(slide.doingTick == tick && slide.doing == (tick < 20));
                CHECK(slide.started == (tick == 0) && slide.finished == (tick == 20));
                double const amount = tick < 20 ? speed.initial * (1.0 - .015 * tick) : 0.0;
                CHECK(std::abs(slide.x - direction.x * amount) < 1e-12);
                CHECK(std::abs(slide.z - direction.z * amount) < 1e-12);
                auto const next=slide.nextStep();
                CHECK(next.has_value()==(tick<19));
                if(next){
                    double const expected=speed.initial*(1.-.015*(tick+1));
                    CHECK(std::abs(next->x-direction.x*expected)<1e-12);
                    CHECK(std::abs(next->z-direction.z*expected)<1e-12);
                }
                ++samples;
            }
            slide.step({}, motion, true, false, 0, 0);
            CHECK(!slide.doing && !slide.finished && !slide.started);
        }
    }
    CHECK(samples == 756);
}

void testCrawlRequest(bool substitute) {
    Input       input{.fastMove = !substitute, .forward = true, .sprinting = true, .onGround = true};
    Motion      motion;
    SuperSprint sprint;
    Crawl       crawl;
    Slide       slide;
    for (int tick = 0; tick < 28; ++tick) {
        input.runBlocked = crawl.doing;
        motion.step(input);
        sprint.step(input, motion, substitute);
        crawl.step(input, motion, CrawlInput{.active = tick >= 3}, sprint.doing);
        slide.step(input, motion, crawl, 0, .13f);
        CHECK(crawl.requestSlide == (tick == 3));
        CHECK(slide.doing == (tick >= 3 && tick < 23));
        CHECK(slide.finished == (tick == 23));
        CHECK(crawl.doing == (tick >= 3));
        if (tick >= 3) input.sprinting = false;
    }
    CHECK(motion.stamina == (substitute ? 2000 : 1996));
}

void testStopsAndGates() {
    Input  input;
    Motion motion;
    Slide  slide;
    slide.step(input, motion, true, true, 0, .13f);
    CHECK(!slide.doing);
    slide.step(input, motion, true, true, 0, .13f);
    CHECK(!slide.doing);
    slide.step(input, motion, true, false, 0, .13f);
    CHECK(!slide.doing);
    slide.step(input, motion, true, true, 0, .13f, false);
    CHECK(!slide.doing);
    slide.step(input, motion, true, false, 0, .13f);
    CHECK(!slide.doing); // A rejected request does not linger until permission changes.
    slide.step(input, motion, true, true, 0, .13f);
    CHECK(slide.doing);
    slide.step(input, motion, true, false, 0, .13f);
    CHECK(slide.doingTick == 1);
    slide.step(input, motion, false, false, 0, .13f);
    CHECK(!slide.doing && slide.finished && slide.doingTick == 0);
    slide.step(input, motion, true, true, 0, .13f);
    CHECK(!slide.doing);
    slide.step(input, motion, true, true, 0, .13f);
    CHECK(slide.started);
    for (auto flag : {&Input::enabled, &Input::spectator, &Input::flying, &Input::fallFlying, &Input::inFluid}) {
        Slide blocked = slide;
        Input state   = input;
        state.*flag   = !(state.*flag);
        blocked.step(state, motion, true, false, 0, .13f);
        CHECK(blocked.finished && !blocked.doing);
    }
    motion.exhausted = true;
    slide.step(input, motion, true, false, 0, .13f);
    CHECK(slide.finished && !slide.doing);
    slide.reset();
    CHECK(!slide.started && !slide.finished && slide.x == 0 && slide.z == 0);
}
} // namespace

int main() {
    CHECK(std::abs(TravelStep::airDrag(.72548f,.396f)-.6601868f)<.00001f);
    CHECK(TravelStep::airDrag(-.7f,-.38f)==-.7f*.91f);
    CHECK(TravelStep::airDrag(.7f,0.f)==0.f);
    CHECK(TravelStep::airDrag(.7f,-.2f)==-.2f);
    CHECK(TravelStep::airDrag(.7f,.9f)==.9f);
    // Long Jump, Castaway and the short climb jump queue one launch.
    for(int i=0;i<16;++i){
        bool const leap=i&1,ledge=i&2,rope=i&4,held=i&8;
        CHECK(TravelStep::launches(leap,ledge,rope,held)==(i>=1 && i<=3));
    }
    // The short climb jump from a live run. The host already stands at the
    // takeoff point, takes the rise once and never again from higher up.
    TravelStep hop{613.7f,146.2187f,-3520.5f,0,0,false,true,.5523f};
    CHECK(!hop.take(613.7f,146.0648f,-3520.5f) && !hop.consumed);
    CHECK(hop.take(613.7f,146.2187f,-3520.5f) && hop.launch && hop.dy==.5523f);
    CHECK(!hop.take(613.7f,146.2187f,-3520.5f) && !hop.take(613.7f,146.771f,-3520.5f));
    TravelStep path{0,146.615f,0,0,.376f,false,false,.331f,true};
    CHECK(std::abs(path.pathRise(146.947f)+.001f)<.0001f);
    CHECK(path.pathRise(146.615f)==path.dy);
    CHECK(path.pathRise(149.f)==path.dy);
    path.path=false;
    CHECK(path.pathRise(146.947f)==path.dy);
    // A powered line may cover nearly a block per tick. An extra host tick
    // must not pin the rider to the previous point before the next sample.
    TravelStep ride{609.5f,146.5222f,-3516.1851f,0.f,.944f,false,false,-.002f,true};
    CHECK(TravelStep::applyGrip(true,true,ride.consumed));
    CHECK(ride.take(609.5f,146.5222f,-3516.1851f) && ride.path);
    CHECK(!TravelStep::applyGrip(true,true,ride.consumed));
    CHECK(!TravelStep::applyGrip(true,false,false));
    CHECK(TravelStep::applyGrip(false,false,false));
    TravelStep cast{613.7f,145.975f,-3521.9805f,-.15f,0.f,false,true,.3f};
    CHECK(!cast.take(613.7f,146.275f,-3521.9805f));
    CHECK(cast.take(613.7f,145.975f,-3521.9805f) && cast.launch && cast.dy==.3f);
    CHECK(!cast.take(613.7f,145.975f,-3521.9805f));
    TravelStep launch{614.5f,146.f,-3516.829f,0.f,.7f,false,true,.49f};
    CHECK(!launch.take(614.5f,146.f,-3516.493f));
    CHECK(launch.take(614.5f,146.f,-3516.829f) && launch.launch && launch.dy==.49f);
    CHECK(!launch.take(614.5f,146.f,-3516.829f));
    TravelStep queued{613.5f,146.f,-3519.045f,0.f,.220f};
    CHECK(!queued.take(613.5f,146.f,-3519.226f));
    CHECK(!queued.take(613.5f,147.f,-3519.045f));
    CHECK(!queued.take(613.51f,146.f,-3519.045f));
    CHECK(queued.take(613.5f,146.f,-3519.046f));
    CHECK(!queued.take(613.5f,146.f,-3519.045f));
    testJavaGrid();
    testCrawlRequest(false);
    testCrawlRequest(true);
    testStopsAndGates();
    std::puts("PASS Slide 756 Java samples, sprint/crawl transitions, cancellation and restart gates");
}
