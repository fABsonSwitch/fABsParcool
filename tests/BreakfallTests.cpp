#include "../src/Breakfall.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>

namespace {
using parcool::Breakfall;
using parcool::Input;
using parcool::Motion;
using Mode = Breakfall::Mode;

void check(bool passed, int line) {
    if (passed) return;
    std::fprintf(stderr, "Breakfall check failed at line %d\n", line);
    std::exit(EXIT_FAILURE);
}
#define CHECK(condition) check((condition), __LINE__)

// Matrix from the original onTickInLocalClient, onTickInServer and
// onLand methods in ParCool 4.0.2.0. The event stores a float distance,
// so 7.2f is just below the perfect threshold, 4.8f just above the late one.
void testJavaLandings() {
    int             samples = 0, starts = 0, perfects = 0, cancellations = 0;
    constexpr float heights[]{1.f, 4.79f, 4.8f, 5.99f, 6.f, 7.19f, 7.2f, 7.21f, 20.f};
    for (auto mode : {Mode::None, Mode::Tap, Mode::Roll}) {
        for (int held : {0, 1, 3, 4, 12}) {
            Breakfall action;
            action.sample(mode != Mode::None, mode == Mode::Roll);
            for (int i = 0; i < held; ++i) action.serverTick();
            for (int window : {0, 3}) {
                bool const perfect = window == 3 && held <= 3;
                for (int h = 0; h < 9; ++h) {
                    for (float multiplier : {1.f, .65f}) {
                        for (double base : {.4, 1.}) {
                            ++samples;
                            auto const result = action.land(true, heights[h], multiplier, window, base);
                            CHECK(result.mode == mode && result.distance == heights[h]);
                            if (mode == Mode::None) {
                                CHECK(!result.perfect && !result.cancelled && result.multiplier == multiplier);
                                continue;
                            }
                            ++starts;
                            perfects      += result.perfect;
                            cancellations += result.cancelled;
                            CHECK(result.perfect == perfect);
                            int const count = base == 1. ? 8 : window == 0 ? 4 : perfect ? 7 : 2;
                            CHECK(result.cancelled == (h < count));
                            float const normal  = window == 0 ? .6f : perfect ? .52f : .68f;
                            float const boosted = window == 3 && !perfect ? .2f : 0.f;
                            CHECK(result.multiplier == multiplier * (base == 1. ? boosted : normal));
                        }
                    }
                }
            }
        }
    }
    CHECK(samples == 1080 && starts == 720 && perfects == 216 && cancellations == 500);
}

void testTiming() {
    Breakfall action;
    action.sample(true, false);
    auto const unshod=action.land(true,8,1,0,Breakfall::reductionFor(false));
    auto const worn=action.land(true,8,1,0,Breakfall::reductionFor(true));
    CHECK(!unshod.cancelled && std::abs(unshod.multiplier-.6f)<1.e-6f);
    CHECK(worn.cancelled && std::abs(worn.multiplier-.45f)<1.e-6f);
    CHECK(!action.land(true,8.25f,1,0,Breakfall::reductionFor(true)).cancelled);
    action.serverTick();
    CHECK(action.land(true, 6, 1, 1).perfect);
    action.sample(true, true);
    action.serverTick();
    auto const roll = action.land(true, 6, 1, 1);
    CHECK(roll.mode == Mode::Roll && !roll.perfect && !roll.cancelled);
    action.sample(false, false);
    action.serverTick();
    CHECK(action.land(true, 6, 1, 1).mode == Mode::None);
    action.sample(true, true);
    action.serverTick();
    CHECK(action.land(true, 6, 1, 1).perfect);
    CHECK(!action.land(true, 6, 1).cancelled && action.land(true, 5.99f, 1).cancelled);
    CHECK(action.land(false, 6, 1).mode == Mode::None);
    CHECK(action.land(true, 6, 0).mode == Mode::None);
    CHECK(action.land(true, 0, 1).mode == Mode::None);
    action.reset();
    CHECK(action.land(true, 6, 1).mode == Mode::None);
}

void testEffects(bool roll) {
    Input     input;
    Motion    motion;
    Breakfall action;
    action.sample(true, roll);
    action.serverTick();
    auto const landing = action.land(true, 6, 1, 2);
    CHECK(motion.stamina == 2000);
    for (int i = 0; i < 11; ++i) {
        motion.step(input);
        auto const effect = action.localTick(
            i == 0 ? landing : Breakfall::Landing{},
            input,
            motion,
            i == 0 ? 90.f : 22.f,
            i == 0 ? .13f : .1f
        );
        CHECK(effect.active == (i < 10) && effect.started == (i == 0));
        CHECK(effect.perfect == (i < 10) && effect.roll == (i < 10 && roll));
        CHECK(std::abs(effect.x - (i < 10 && roll ? -.3579295f : 0.f)) < 1e-6f);
        CHECK(std::abs(effect.z) < 1e-6f);
        CHECK(motion.stamina == 1950);
    }
    input.useStamina = false;
    motion.step(input);
    CHECK(action.localTick(landing, input, motion, 0, .1f).active && motion.stamina == 2000);
    input.enabled = false;
    CHECK(!action.localTick({}, input, motion, 0, .1f).active);
}

void testPermissions() {
    Input  input;
    Motion motion;
    CHECK(Breakfall::eligible(input, motion, true));
    CHECK(!Breakfall::eligible(input, motion, false));
    for (auto flag :
         {&Input::enabled,
          &Input::standing,
          &Input::inFluid,
          &Input::fallFlying,
          &Input::flying,
          &Input::spectator,
          &Input::swimPose}) {
        Input blocked = input;
        blocked.*flag = !(blocked.*flag);
        CHECK(!Breakfall::eligible(blocked, motion, true));
    }
    input.standing = false;
    input.slowed   = true;
    CHECK(Breakfall::eligible(input, motion, true));
    motion.exhausted = true;
    CHECK(!Breakfall::eligible(input, motion, true));
}
} // namespace

int main() {
    testJavaLandings();
    testTiming();
    testEffects(false);
    testEffects(true);
    testPermissions();
    std::puts("PASS 1080 Java Breakfall event samples, release timing, effects and eligibility");
}
