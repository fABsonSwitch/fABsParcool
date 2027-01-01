#include "../src/TrickJump.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>

namespace {
using parcool::Input;
using parcool::Motion;
using parcool::SuperSprint;
using parcool::TrickJump;
using Type = TrickJump::Type;

void check(bool passed, int line) {
    if (passed) return;
    std::fprintf(stderr, "Trick Jump check failed at line %d\n", line);
    std::exit(EXIT_FAILURE);
}
#define CHECK(condition) check((condition), __LINE__)

// Exact input grid from ParCool 4.0.2.0 TrickJump.canStart and
// onStartInClient, with fixture collision and nextInt(8) results.
void testJavaGrid() {
    TrickJump          trick;
    Input              input;
    Motion             motion;
    SuperSprint        sprint;
    std::array<int, 4> totals{};
    int                mirrors = 0;
    for (int forward : {0, 1, 5, 6}) {
        for (int back : {0, 1, 5, 6}) {
            for (bool fast : {false, true}) {
                sprint.doing = fast;
                for (double obstruction : {0.0, 0.0001, -0.000101}) {
                    bool const clear = TrickJump::isPathClear(0, 3.5, obstruction, 3.5);
                    for (int floor : {1, 3, 4}) {
                        for (int draw = 0; draw < 8; ++draw) {
                            for (int t = -6; t < 0; ++t) {
                                input.onGround = t >= -floor;
                                CHECK(
                                    trick.step(input, motion, sprint, t > -forward, t > -back, clear, draw)
                                    == Type::None
                                );
                            }
                            input.onGround = false;
                            trick.onJump();
                            Type const type = trick.step(input, motion, sprint, forward > 0, back > 0, clear, draw);
                            ++totals[static_cast<unsigned>(type)];
                            if (type == Type::Stride && trick.strideMirror) ++mirrors;
                            CHECK(!trick.jumped);
                            CHECK(motion.stamina == 2000 && motion.speedBonus() == 0.0f);
                        }
                    }
                }
            }
        }
    }
    CHECK(totals[0] == 488 && totals[1] == 1152 && totals[2] == 408 && totals[3] == 256);
    CHECK(mirrors == 128);
}

void testPriority() {
    TrickJump   trick;
    Motion      motion;
    SuperSprint sprint;
    Input       input;
    sprint.doing = true;
    auto jump    = [&](bool forward, bool back, bool clear) {
        trick.onJump();
        return trick.step(input, motion, sprint, forward, back, clear, 1);
    };
    CHECK(jump(true, true, false) == Type::Back);
    CHECK(jump(true, false, false) == Type::None);
    CHECK(jump(false, false, true) == Type::Stride && trick.strideMirror);
    CHECK(jump(false, false, true) == Type::Stride && !trick.strideMirror);
    CHECK(trick.step(input, motion, sprint, false, false, true, 1) == Type::None);
    trick.reset();
    CHECK(!trick.jumped && !trick.strideMirror && trick.choice == Type::None);
    CHECK(!TrickJump::isPathClear(3.5, 0, 3.5, 0.00011));
    CHECK(TrickJump::isPathClear(3.5, 0, 3.5, -0.0001));
}

void testPermission() {
    Motion      motion;
    SuperSprint sprint;
    {
        TrickJump denied;
        denied.onJump();
        CHECK(denied.step({}, motion, sprint, true, true, true, 1, true, false, true) == Type::None);
        CHECK(!denied.jumped && !denied.strideMirror);
        CHECK(denied.step({}, motion, sprint, true, true, true, 1) == Type::None);
        denied.onJump();
        CHECK(denied.step({}, motion, sprint, true, true, true, 1) == Type::Back);
    }
    for (auto flag :
         {&Input::standing, &Input::enabled, &Input::inFluid, &Input::flying, &Input::fallFlying, &Input::spectator}) {
        Input input;
        input.*flag = !(input.*flag);
        TrickJump trick;
        trick.onJump();
        CHECK(trick.step(input, motion, sprint, true, true, true, 1) == Type::None);
    }
    TrickJump trick;
    trick.onJump();
    CHECK(trick.step({}, motion, sprint, true, true, true, 1, false) == Type::None);
    CHECK(trick.step({}, motion, sprint, true, true, true, 1, true, true) == Type::None);
    motion.exhausted = true;
    CHECK(trick.step({}, motion, sprint, true, true, true, 1) == Type::None);
}
} // namespace

int main() {
    testJavaGrid();
    testPriority();
    testPermission();
    std::puts("PASS Trick Jump 2304 samples, orientation, input priority and gates");
}
