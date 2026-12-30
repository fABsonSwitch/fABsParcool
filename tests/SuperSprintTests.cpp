#include "../src/SuperSprint.h"

#include <cstdio>
#include <cstdlib>
#include <initializer_list>

namespace {
using parcool::Input;
using parcool::Motion;
using parcool::SuperSprint;

void check(bool passed, int line) {
    if (passed) return;
    std::fprintf(stderr, "Super Sprint check failed at line %d\n", line);
    std::exit(EXIT_FAILURE);
}
#define CHECK(condition) check((condition), __LINE__)

void testSources() {
    for (int bits = 0; bits < 8; ++bits) {
        Input       input;
        Motion      motion;
        SuperSprint sprint;
        motion.running        = (bits & 1) != 0;
        input.sprinting       = (bits & 2) != 0;
        bool const substitute = (bits & 4) != 0;
        bool const expected   = bits == 1 || bits == 3 || bits == 6 || bits == 7;
        sprint.step(input, motion, substitute);
        sprint.step(input, motion, substitute);
        CHECK(!sprint.doing);
        sprint.step(input, motion, substitute);
        CHECK(sprint.doing == expected);
        sprint.step(input, motion, substitute);
        CHECK(sprint.doing == expected);
        CHECK(motion.stamina == Motion::maxStamina);
    }
}

void testGates() {
    Input       input{.allowRun = false, .sprinting = true, .slowed = true, .standing = false, .runBlocked = true};
    Motion      motion;
    SuperSprint sprint;
    motion.step(input);
    sprint.step(input, motion);
    CHECK(!sprint.doing);
    sprint.step(input, motion, true);
    CHECK(!sprint.doing);
    sprint.step(input, motion, true);
    CHECK(sprint.doing && motion.speedBonus() == 0.0f);
    for (auto flag : {&Input::enabled, &Input::spectator, &Input::flying, &Input::fallFlying, &Input::inFluid}) {
        Input blocked = input;
        blocked.*flag = !(blocked.*flag);
        sprint.step(blocked, motion, true);
        CHECK(!sprint.doing);
        sprint.step(blocked, motion, true);
        CHECK(!sprint.doing);
        sprint.step(input, motion, true);
        CHECK(!sprint.doing);
        sprint.step(input, motion, true);
        CHECK(sprint.doing);
    }
    sprint.step(input, motion, true, false);
    CHECK(!sprint.doing);
    motion.exhausted = true;
    sprint.step(input, motion, true);
    CHECK(!sprint.doing);
}

void testTiming() {
    Input       input;
    Motion      motion;
    SuperSprint sprint;
    CHECK(sprint.tickSinceStarted == 100);
    // The Java base timer is 100 even before the first activation.
    for (int i = 1; i <= 12; ++i) {
        sprint.step(input, motion);
        CHECK(sprint.notDoingTick == i && sprint.longJumpWindow() == (i < 11));
    }
    motion.running = true;
    sprint.step(input, motion);
    CHECK(sprint.doing && sprint.notDoingTick == 13 && sprint.doingTick == 0 && sprint.tickSinceStarted == 0);
    for (int i = 1; i <= 14; ++i) {
        sprint.step(input, motion);
        CHECK(sprint.doingTick == i && sprint.notDoingTick == 0 && sprint.tickSinceStarted == i);
        CHECK(sprint.longJumpWindow() == (i >= 14));
    }
    motion.running = false;
    sprint.step(input, motion);
    CHECK(!sprint.doing && sprint.notDoingTick == 0 && sprint.doingTick == 15 && sprint.longJumpWindow());
    for (int i = 1; i <= 11; ++i) {
        sprint.step(input, motion);
        CHECK(sprint.notDoingTick == i && sprint.tickSinceStarted == 15 + i);
        CHECK(sprint.longJumpWindow() == (i < 11));
    }
    motion.running = true;
    sprint.step(input, motion);
    CHECK(sprint.tickSinceStarted == 0 && !sprint.longJumpWindow());
    sprint.reset();
    CHECK(!sprint.doing && !sprint.notDoingTick && !sprint.doingTick && sprint.tickSinceStarted == 100);
}

void testCostOrdering() {
    Input       input{.fastMove = true, .forward = true, .sprinting = true};
    Motion      motion;
    SuperSprint sprint;
    for (int tick = 0; tick < 2; ++tick) {
        motion.step(input);
        sprint.step(input, motion);
        CHECK(!motion.running && !sprint.doing && motion.stamina == 2000);
    }
    for (int tick = 1; tick <= 1000; ++tick) {
        motion.step(input);
        sprint.step(input, motion);
        CHECK(motion.running && motion.stamina == 2000 - 2 * tick);
        CHECK(sprint.doing == (tick < 1000));
    }
    input.useStamina = false;
    for (int tick = 0; tick < 2; ++tick) {
        motion.step(input);
        sprint.step(input, motion);
        CHECK(motion.running && !sprint.doing);
    }
    motion.step(input);
    sprint.step(input, motion);
    CHECK(sprint.doing && sprint.tickSinceStarted == 0 && motion.stamina == 2000);
}
} // namespace

int main() {
    testSources();
    testGates();
    testTiming();
    testCostOrdering();
    std::puts("PASS Super Sprint sources, permission gates, inherited counters and ordering");
}
