#include "../src/LongJump.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>

namespace {
using parcool::Input;
using parcool::LongJump;
using parcool::Motion;
using parcool::SuperSprint;

void check(bool passed, int line) {
    if (passed) return;
    std::fprintf(stderr, "Long Jump check failed at line %d\n", line);
    std::exit(EXIT_FAILURE);
}
#define CHECK(condition) check((condition), __LINE__)

struct Sample {
    double vx, vy, vz;
    float  viewYaw;
    double vanillaY, jumpY;
    double x[4], z[4];
};

// ParCool 4.0.2.0 LongJump.canStart + onStartInLocalClient. For each
// input, columns are one, two, six and eleven held SHIFT samples.
constexpr Sample samples[] = {
    {0,
     0,       .2,
     90,              .42,
     .4900014,                       {0, -.002260648059582063, -.011302768928406393, -.0226025908117462},
     {.7, .699996349612161, .6999087422046898, .699634992613003}                                            },
    {.2,
     0,       0,
     125,             .6,
     .700002,                        {.7, .6999983420455095, .6999585535590587, .6998342171157598},
     {0, .001523526677778345, .007617302640063261, .015233796439877906}                                     },
    {.02,
     .03,     -.3,
     -178,
     .35,                  .4083345,
     {.046563268613645445, .04455269989783879, .03650690052306012, .026443157480727345},
     {-.6984496130831582, -.6985807447473864, -.699047384813218, -.6995003641331785}                        },
    {.002, 0, 0,   2, .42, 0,        {},                                                                  {}},
    {0,    0, 0,   0, .42, 0,        {},                                                                  {}},
    {0,
     .1,      0,
     -33,
     .51,                  .5950017,
     {0, .0017593716992714422, .008796636032201642, .01759188284469408},
     {.7, .6999977890045251, .6999447258137723, .6997789119843342}                                          },
    {-.2,
     0,       .3,
     -95,
     .35,                  .4083345,
     {-.38829013497163467, -.3854889245258388, -.3741958481240013, -.3598858920009099},
     {.5824352076271744, .5842929822168944, .5915889343511753, .6004016528447514}                           },
};

void testJavaSamples() {
    int           count = 0, starts = 0;
    constexpr int holds[] = {1, 2, 6, 11, 12};
    Input const   input{.onGround = true};
    for (int col = 0; col < 5; ++col) {
        for (int idle : {0, 10, 11}) {
            for (int age : {13, 14, 33}) {
                SuperSprint sprint;
                sprint.notDoingTick     = idle;
                sprint.tickSinceStarted = idle + age;
                for (auto const& sample : samples) {
                    Motion   motion;
                    LongJump jump;
                    auto     tick = [&](bool key) {
                        return jump.step(input, motion, sprint, key, sample.vx, sample.vy, sample.vz, sample.viewYaw);
                    };
                    CHECK(!tick(false));
                    for (int i = 0; i < holds[col]; ++i) CHECK(!tick(true));
                    bool const expected = col != 4 && idle < 11 && age >= 14 && sample.jumpY != 0;
                    CHECK(tick(false) == expected && jump.started == expected);
                    CHECK(motion.stamina == (expected ? 1950 : 2000));
                    CHECK(jump.cooldownTick == (expected ? 30 : 0));
                    ++count;
                    if (!expected) continue;
                    ++starts;
                    CHECK(std::abs(jump.x - sample.x[col]) < 1e-9);
                    CHECK(std::abs(jump.z - sample.z[col]) < 1e-9);
                    CHECK(std::abs(jump.jumpY(sample.vanillaY) - sample.jumpY) < 1e-12);
                }
            }
        }
    }
    CHECK(count == 315 && starts == 80);
}

void testCooldown() {
    Input       input{.onGround = true};
    Motion      motion;
    SuperSprint sprint;
    sprint.tickSinceStarted = 14;
    LongJump jump;
    auto     tick = [&](bool held) { return jump.step(input, motion, sprint, held, 0, 0, .3, 45); };
    CHECK(!tick(false) && !tick(true) && tick(false));
    CHECK(jump.showStatus(sprint, motion) && jump.progress(sprint) == 1.f);
    for (int i = 1; i < 30; ++i) {
        CHECK(!tick(i % 2 != 0));
        CHECK(!jump.started && jump.cooldownTick == 30 - i);
        CHECK(jump.showStatus(sprint, motion) == (i < 10));
    }
    CHECK(tick(false) && motion.stamina == 1900);
    jump.reset();
    CHECK(!jump.started && jump.cooldownTick == 0);
    input.useStamina = false;
    motion.step(input);
    CHECK(!tick(false) && !tick(true) && tick(false));
    CHECK(motion.stamina == Motion::maxStamina);
}

void testRestrictions() {
    auto attempt = [](Input input, bool allow, bool hidden, bool exhausted) {
        LongJump jump;
        Motion   motion;
        motion.exhausted = exhausted;
        SuperSprint sprint;
        sprint.tickSinceStarted = 22;
        for (bool held : {false, true, false}) {
            jump.step(input, motion, sprint, held, .2, 0, 0, 0, allow, hidden);
        }
        return jump.started;
    };
    Input input{.onGround = true, .standing = false};
    CHECK(attempt(input, true, false, false));
    CHECK(!attempt(input, false, false, false));
    CHECK(!attempt(input, true, true, false));
    CHECK(!attempt(input, true, false, true));
    for (auto flag :
         {&Input::enabled, &Input::onGround, &Input::inFluid, &Input::flying, &Input::fallFlying, &Input::spectator}) {
        Input blocked = input;
        blocked.*flag = !(blocked.*flag);
        CHECK(!attempt(blocked, true, false, false));
    }
}
} // namespace

int main() {
    testJavaSamples();
    testCooldown();
    testRestrictions();
    std::puts("PASS 315 Long Jump Java cases, 80 impulses, cooldown, stamina and shared gates");
}
