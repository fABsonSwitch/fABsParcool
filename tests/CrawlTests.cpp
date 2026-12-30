#include "../src/Crawl.h"

#include <cstdio>
#include <cstdlib>
#include <initializer_list>

namespace {
using namespace parcool;

void check(bool passed, int line) {
    if (passed) return;
    std::fprintf(stderr, "Crawl check failed at line %d\n", line);
    std::exit(EXIT_FAILURE);
}
#define CHECK(condition) check((condition), __LINE__)

void testLifecycle() {
    Input      input{.standing = false};
    Motion     motion;
    CrawlInput held{.active = true};
    Crawl      crawl;
    for (int tick = 1; tick <= 2; ++tick) {
        crawl.step(input, motion, held, true);
        CHECK(crawl.notDoingTick == tick && !crawl.doing && !crawl.started && !crawl.requestSlide);
    }
    crawl.step(input, motion, held, true);
    CHECK(crawl.notDoingTick == 3 && crawl.doing && crawl.started && !crawl.finished && crawl.requestSlide);
    for (int i = 0; i < 100; ++i) {
        crawl.step(input, motion, held, true);
        CHECK(crawl.notDoingTick == 0 && crawl.doing && !crawl.started && !crawl.finished && !crawl.requestSlide);
    }
    CHECK(motion.stamina == Motion::maxStamina && !motion.exhausted);
    // A current dry swimming pose permits start but cannot sustain itself.
    input.swimPose = true;
    crawl.step(input, motion, {}, true);
    CHECK(crawl.finished && !crawl.doing && !crawl.started && !crawl.requestSlide && crawl.notDoingTick == 0);
    crawl.step(input, motion, {});
    CHECK(!crawl.doing && !crawl.finished);
    crawl.step(input, motion, {});
    CHECK(!crawl.doing);
    crawl.step(input, motion, {});
    CHECK(crawl.started && crawl.doing && !crawl.requestSlide);
    crawl.step(input, motion, {.canCrouch = false}, true);
    CHECK(crawl.doing && !crawl.requestSlide);
    crawl.reset();
    CHECK(!crawl.doing && !crawl.finished && !crawl.started && !crawl.requestSlide && crawl.notDoingTick == 0);
}

void testPoseRules() {
    for (auto forced : {ForcedPose::none, ForcedPose::swimming, ForcedPose::other}) {
        for (int bits = 0; bits < 16; ++bits) {
            Input      input{.swimPose = (bits & 2) != 0};
            CrawlInput sample{.active        = (bits & 1) != 0,
                              .canCrouch     = (bits & 4) != 0,
                              .otherSwimMark = (bits & 8) != 0,
                              .forcedPose    = forced};
            Crawl idle{.notDoingTick = 2};
            idle.step(input, {}, sample, true);
            CHECK(idle.doing == (forced == ForcedPose::none && (bits & 3) != 0));
            CHECK(idle.started == idle.doing && idle.requestSlide == idle.started && !idle.finished);
            Crawl active{.doing = true};
            active.step(input, {}, sample, true);
            // Without forced swimming only these three combinations stop.
            bool const stop = forced != ForcedPose::swimming && (bits == 0 || bits == 4 || bits == 6);
            CHECK(active.finished == stop && active.doing != stop && !active.started && !active.requestSlide);
        }
    }
}

void testGates() {
    auto blocked = [](Input input, Motion motion, CrawlInput sample, bool allowed = true) {
        sample.active        = true;
        sample.otherSwimMark = true;
        input.swimPose       = true;
        for (bool doing : {false, true}) {
            Crawl crawl{.doing = doing, .notDoingTick = 3};
            crawl.step(input, motion, sample, true, allowed);
            CHECK(!crawl.doing && !crawl.started && !crawl.requestSlide && crawl.finished == doing);
        }
    };
    for (auto flag : {&Input::enabled, &Input::spectator, &Input::flying, &Input::fallFlying, &Input::inFluid}) {
        Input input;
        input.*flag = !(input.*flag);
        blocked(input, {}, {});
    }
    for (auto conflict : {&CrawlInput::dive, &CrawlInput::horizontalWallRun, &CrawlInput::hangOn,
                          &CrawlInput::dodge, &CrawlInput::hideInBlock}) {
        CrawlInput sample;
        sample.*conflict = true;
        blocked({}, {}, sample);
    }
    Motion tired;
    tired.exhausted = true;
    blocked({}, tired, {});
    blocked({}, {}, {}, false);
}
} // namespace

int main() {
    testLifecycle();
    testPoseRules();
    testGates();
    std::puts("Crawl lifecycle, pose rules, exclusions and gates passed.");
}
