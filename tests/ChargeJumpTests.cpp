#include "../src/ChargeJump.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string_view>

namespace {
using parcool::ChargeJump;
using parcool::Input;
using parcool::Motion;

void check(bool passed, int line) {
    if (passed) return;
    std::fprintf(stderr, "Charge Jump check failed at line %d\n", line);
    std::exit(EXIT_FAILURE);
}
#define CHECK(condition) check((condition), __LINE__)

struct Fixture {
    Input      input{.onGround = true};
    Motion     motion;
    ChargeJump jump;

    void tick(bool shift, float forward = 0.0f, float left = 0.0f, bool allowed = true) {
        motion.step(input);
        jump.step(input, motion, shift, forward, left, allowed);
    }
    void repeat(bool shift, int ticks) {
        for (int i = 0; i < ticks; ++i) tick(shift);
    }
};

// Recorded with the unmodified ParCool 4.0.2.0 ChargeJump and SHIFT
// InputState methods. '.' means inactive, '0' is the last active tick
// before a finish and 'A' is the maximum charge of ten.
void testJavaTrace() {
    constexpr std::string_view trace = "......123456789AAAAA.....................1234543210..........1234...1210......"
                                       "12345........1234567801234543210";
    static_assert(trace.size() == 110);
    Fixture f;
    int     debits = 0;
    for (int i = 1; i <= 110; ++i) {
        bool const shift = (i >= 7 && i <= 20) || (i >= 25 && i <= 34) || (i >= 42 && i < 47) || (i >= 62 && i <= 70)
                        || (i >= 79 && i < 85) || (i >= 92 && i <= 105);
        f.input.onGround = i != 21 && i != 22 && i != 84 && i != 85 && i != 100;
        if (i == 21 || i == 30 || i == 84) {
            double const y = f.jump.onJump();
            CHECK(std::abs(y - (i == 21 ? 0.16 : i == 84 ? 0.08 : 0.0)) < 1e-12);
        }
        int const prior = f.jump.chargingTick;
        f.tick(shift, i == 66 ? 0.1f : 0.f, i == 67 ? 0.0001f : i == 68 ? 0.00010001f : 0.f);
        char const expected = trace[static_cast<std::size_t>(i - 1)];
        // Tick 67 charges during the inherited restart delay without activation.
        int const charge = i == 67 ? 1 : expected == '.' ? 0 : expected == 'A' ? 10 : expected - '0';
        CHECK(f.jump.doing == (expected != '.') && f.jump.chargingTick == charge);
        CHECK(f.jump.progress() == static_cast<float>(charge) / 10.f);
        CHECK(f.jump.progress(0.5f) == (f.jump.finished ? 0.f : static_cast<float>(prior + charge) / 20.f));
        if (f.jump.finished && f.jump.jumpTriggered) ++debits;
        CHECK(debits == (i < 21 ? 0 : i < 84 ? 1 : 2));
    }
}

void testKeyEdges() {
    Fixture f;
    f.repeat(false, 5);
    f.repeat(true, 16);
    CHECK(!f.jump.doing);
    f.repeat(false, 6); // The first release sample is tick zero.
    f.tick(true);
    CHECK(!f.jump.doing);
    f.repeat(false, 7);
    f.tick(true);
    CHECK(f.jump.started && f.jump.doing && f.jump.chargingTick == 1);
    f.tick(true, -0.001f);
    CHECK(f.jump.finished && !f.jump.jumpTriggered && f.motion.stamina == Motion::maxStamina);
    CHECK(f.jump.onJump() == 0.0);
    f.jump.reset();
    CHECK(!f.jump.isCharging() && !f.jump.finished && !f.jump.started);
}

void testCosts() {
    Fixture f;
    f.repeat(false, 6);
    f.repeat(true, 10);
    CHECK(f.jump.onJump(1.5) == 0.24);
    CHECK(f.jump.onJump() == 0.0); // Ignore duplicate delivery of the same jump.
    CHECK(f.motion.stamina == 2000);
    f.tick(false);
    CHECK(f.jump.finished && f.jump.jumpTriggered && f.motion.stamina == 1950);
    f.repeat(false, 29);
    CHECK(f.motion.stamina == 1950 && !f.jump.jumpTriggered);
    f.tick(false);
    CHECK(f.motion.stamina == 1960);
    f.motion.consume(f.input, 1940);
    f.repeat(true, 4);
    CHECK(f.jump.onJump() > 0.0);
    f.tick(false);
    CHECK(f.motion.exhausted && f.motion.stamina == 0);
    f.input.useStamina = false;
    f.repeat(false, 7);
    f.repeat(true, 10);
    CHECK(f.jump.onJump() == 0.16);
    f.tick(false);
    CHECK(!f.motion.exhausted && f.motion.stamina == 2000);
}

void testPermission() {
    Fixture f;
    f.repeat(false, 6);
    f.tick(true, 0, 0, false);
    CHECK(!f.jump.doing && f.jump.onJump() == 0.0);
    f.input.inFluid = true;
    f.tick(true);
    CHECK(!f.jump.doing);
    f.input.inFluid  = false;
    f.input.standing = false; // Sneak pose is valid.
    f.tick(true);
    CHECK(f.jump.doing && f.jump.chargingTick == 3);
    f.input.fallFlying = true;
    f.tick(true);
    CHECK(f.jump.finished && !f.jump.doing && f.motion.stamina == Motion::maxStamina);
}
} // namespace

int main() {
    testJavaTrace();
    testKeyEdges();
    testCosts();
    testPermission();
    std::puts("PASS 110 Java Charge Jump samples, key edges, eligibility, jump timing and stamina");
}
