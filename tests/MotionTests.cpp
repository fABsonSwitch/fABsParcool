#include "../src/Motion.h"

#include <cstdio>
#include <cstdlib>

namespace {
using parcool::Input;
using parcool::Motion;

void check(bool passed, int line) {
    if (passed) return;
    std::fprintf(stderr, "Motion check failed at line %d\n", line);
    std::exit(EXIT_FAILURE);
}
#define CHECK(condition) check((condition), __LINE__)

constexpr Input moving(bool swim) {
    return Input{
        .fastMove  = true,
        .forward   = true,
        .sprinting = !swim,
        .onGround  = !swim,
        .inFluid   = swim,
        .standing  = !swim,
        .swimming  = swim,
        .swimPose  = swim,
    };
}

void checkState(Motion const& m, bool swim, bool active) {
    CHECK(m.running == (active && !swim));
    CHECK(m.swimming == (active && swim));
    CHECK(m.speedBonus() == (active ? (swim ? 0.04f : 0.02f) : 0.0f));
}

Motion ready() {
    Motion m;
    m.step({});
    m.step({});
    return m;
}

// Bit order matches the 16-row Java FastRun probe. FastSwim uses the
// same branches with isSwimming() in place of isSprinting().
void testGates(bool swim) {
    for (int bits = 0; bits < 16; ++bits) {
        Input input                               = moving(swim);
        (swim ? input.swimming : input.sprinting) = (bits & 1) != 0;
        input.slowed                              = (bits & 2) != 0;
        input.fastMove                            = (bits & 4) != 0;
        input.forward                             = (bits & 8) != 0;

        Motion start = ready();
        start.step(input);
        checkState(start, swim, bits == 5 || bits == 13);

        Motion ongoing = ready();
        ongoing.step(moving(swim));
        ongoing.step(input);
        checkState(ongoing, swim, bits == 13);
        CHECK(ongoing.stamina == (bits == 13 ? 1996 : 1998));
    }

    auto denied = [swim](bool Input::* flag) {
        Input input = moving(swim);
        input.*flag = !(input.*flag);
        Motion m    = ready();
        m.step(input);
        checkState(m, swim, false);
        CHECK(m.stamina == Motion::maxStamina);
        m.step(moving(swim));
        checkState(m, swim, true);
        m.step(input);
        checkState(m, swim, false);
    };
    denied(&Input::enabled);
    denied(&Input::flying);
    denied(&Input::fallFlying);
    denied(&Input::spectator);
    denied(&Input::inFluid);
    denied(swim ? &Input::allowSwim : &Input::allowRun);
    denied(swim ? &Input::swimPose : &Input::standing);
    if (!swim) denied(&Input::runBlocked);

    // Neither action has a ground requirement or a dependency on the other.
    Input independent      = moving(swim);
    independent.onGround   = swim;
    independent.allowRun   = !swim;
    independent.allowSwim  = swim;
    independent.runBlocked = swim;
    Motion m               = ready();
    m.step(independent);
    checkState(m, swim, true);
}

void testTransitions() {
    Motion m;
    m.step(moving(false));
    checkState(m, false, false);
    m.step(moving(false));
    checkState(m, false, false);
    m.step(moving(false));
    m.step(moving(false));
    checkState(m, false, true);
    m.step(moving(true));
    checkState(m, true, true);
    m.step(moving(false));
    checkState(m, false, false);
    m.step(moving(false));
    checkState(m, false, false);
    m.step(moving(false));
    checkState(m, false, true);
    CHECK(m.stamina == 1992);
    m.step({});
    checkState(m, false, false);
    CHECK(m.stamina == 1992);
    m.reset();
    CHECK(m.stamina == Motion::maxStamina && !m.exhausted);
    checkState(m, false, false);
}

// ParCoolStamina.tick/consume trace from the 4.0.2.0 JAR. Recovery
// decrements its cooldown first. The last full tick is still exhausted.
void testStamina(bool swim) {
    Input const input = moving(swim);
    Motion      m     = ready();
    for (int tick = 1; tick <= 1000; ++tick) {
        m.step(input);
        checkState(m, swim, true);
        CHECK(m.stamina == 2000 - 2 * tick);
        CHECK(m.exhausted == (tick == 1000));
    }
    int const fullTick = swim ? 529 : 229;
    for (int tick = 1; tick <= fullTick; ++tick) {
        m.step(input); // Continue holding the key during exhaustion.
        checkState(m, swim, false);
        CHECK(m.exhausted);
        CHECK(m.stamina == (tick < 30 ? 0 : (tick - 29) * (swim ? 4 : 10)));
    }
    CHECK(m.stamina == Motion::maxStamina);
    m.step(input);
    CHECK(!m.exhausted && m.stamina == 1998);
    checkState(m, swim, true);
}

void testZeroCost(bool swim) {
    Motion m     = ready();
    Input  input = moving(swim);
    CHECK(input.useStamina);
    for (int i = 0; i < 1003; ++i) m.step(input);
    CHECK(m.exhausted && m.stamina == 0);
    checkState(m, swim, false);

    input.useStamina = false;
    for (int i = 0; i < 1001; ++i) {
        m.step(input);
        checkState(m, swim, true);
        CHECK(!m.exhausted && m.stamina == Motion::maxStamina);
    }
    input.slowed = true;
    m.step(input);
    checkState(m, swim, false);
    input.slowed   = false;
    input.allowRun = input.allowSwim = false;
    m.step(input);
    checkState(m, swim, false);
    m.step(input);
    m.step(moving(swim));
    checkState(m, swim, true);
    CHECK(!m.exhausted && m.stamina == 1998);
}

void testRecoveryAndInfinite() {
    Motion      m   = ready();
    Input const run = moving(false);
    for (int i = 0; i < 10; ++i) m.step(run);
    for (int i = 0; i < 29; ++i) m.step({});
    CHECK(m.stamina == 1980);
    m.step(run); // Ground recovery happens before the working cost.
    CHECK(m.stamina == 1988);
    for (int i = 0; i < 29; ++i) m.step({});
    CHECK(m.stamina == 1988);
    m.step({});
    CHECK(m.stamina == 1992);
    m.step(Input{.onGround = true});
    CHECK(m.stamina == Motion::maxStamina);

    for (int i = 0; i < 1000; ++i) m.step(run);
    CHECK(m.exhausted);
    Input creative    = run;
    creative.infinite = true;
    m.step(creative);
    checkState(m, false, true);
    CHECK(!m.exhausted && m.stamina == 50);
    Input spectator     = run;
    spectator.spectator = true;
    m.step(spectator);
    checkState(m, false, false);
    CHECK(m.stamina == 100);
    m.step({});
    CHECK(m.stamina == 100);
    m.reset();
    for (int i = 0; i < 1001; ++i) m.step(creative);
    CHECK(!m.exhausted && m.stamina == Motion::maxStamina);
}
} // namespace

int main() {
    testGates(false);
    testGates(true);
    testTransitions();
    testStamina(false);
    testStamina(true);
    testZeroCost(false);
    testZeroCost(true);
    testRecoveryAndInfinite();
    std::puts("PASS Fast Run, Fast Swim, input gates, transitions, stamina, recovery, zero cost and infinite mode");
}
