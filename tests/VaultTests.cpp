#include "../src/StepSample.h"
#include "../src/Vault.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>

namespace {
using namespace parcool;
using obstacle::Box;
using obstacle::Vector;

void check(bool ok, int line) {
    if (ok) return;
    std::fprintf(stderr, "Vault check failed at line %d\n", line);
    std::exit(EXIT_FAILURE);
}
#define CHECK(condition) check((condition), __LINE__)

struct Fixture {
    Input        input;
    Motion       motion;
    SuperSprint  sprint{.doing = true};
    Vault        vault;
    Vault::Frame frame{
        {{-.3f, 0, -.3f}, {.3f, 1.8f, .3f}},
        {},
        0,
        .2,
        .1f,
        .6f,
        .6f
    };
    Box wall{
        {-1, 0, .6 },
        {1,  1, 1.6}
    };
    int calls = 0;

    void tick(bool allowed = true, int roll = 1, Box const* extra = nullptr) {
        auto sweep = [&](Box b, Vector v) {
            ++calls;
            CHECK(b.min[0] == -.3f * .5 && b.max[0] == .3f * .5);
            CHECK(b.min[2] == -.3f * .5 && b.max[2] == .3f * .5);
            CHECK(std::abs(b.max[1] - b.min[1] - 1.8f) < 1e-12);
            Box boxes[] = {wall, extra ? *extra : wall};
            return obstacle::sweep(b, v, boxes);
        };
        vault.step(input, motion, sprint, frame, roll, allowed, sweep);
    }
    Fixture() {
        tick();
        tick();
        CHECK(!vault.doing && calls == 0);
    }
};

void testGeometry() {
    struct Case {
        double wall;
        int    calls;
        float  height;
    };
    constexpr Case cases[] = {
        {.5,  1, 0    },
        {.6,  1, 0    },
        {1,   2, 1.01f},
        {1.5, 3, 1.51f},
        {2,   3, 0    }
    };
    for (auto c : cases) {
        Fixture f;
        f.wall.max[1] = c.wall;
        f.tick();
        CHECK(f.calls == c.calls && f.vault.height == c.height);
        CHECK(f.vault.started == (c.height > 0));
        CHECK(f.motion.stamina == (c.height > 0 ? 1950 : 2000));
    }
    Fixture   ceiling;
    Box const roof{
        {-1, 2.5, .4},
        {1,  3.5, 1 }
    };
    ceiling.tick(true, 1, &roof);
    CHECK(!ceiling.vault.started && ceiling.calls == 3);
    Fixture step;
    step.frame.stepHeight = 1.f;
    step.tick();
    CHECK(!step.vault.started && step.calls == 1);
    Fixture beyond;
    // Fixture speed .1 gives a first sweep of .7793129003047944.
    beyond.wall.min[2] = .3f * .5 + .7793129003047944 - .000099;
    beyond.tick();
    CHECK(!beyond.vault.started && beyond.calls == 1);
    beyond.wall.min[2] -= .000002;
    beyond.tick();
    CHECK(beyond.vault.started && beyond.calls == 3);
    Fixture   tallBeyond;
    Box const farWall{
        {-1, 0, 1.8},
        {1,  2, 2.8}
    };
    tallBeyond.tick(true, 1, &farWall);
    CHECK(!tallBeyond.vault.started && tallBeyond.calls == 3);
}

void testTrajectory() {
    // Measured in ParCool 4.0.2.0 Vault.onStartInLocalClient's move point
    // supplier. Actual position can lag the target after a clipped move.
    constexpr double heights[] = {
        .6154687404632568,
        .9468749761581421,
        1.0099999904632568,
        1.0099999904632568,
        1.0099999904632568,
        1.0099999904632568,
        1.0099999904632568,
        .9468749761581421,
        .7574999928474426
    };
    Fixture f;
    for (int i = 0; i < 9; ++i) {
        f.tick();
        CHECK(f.vault.doing && f.vault.started == (i == 0));
        CHECK(f.vault.doingTick == i && f.vault.duration == 9 && f.vault.type == Vault::Type::Forward);
        CHECK(f.vault.x == 0 && f.vault.y + f.frame.position[1] == heights[i]);
        CHECK(std::abs(f.vault.z + f.frame.position[2] - .6f * 2.25 * (i + 1) / 4.) < 1.e-12);
        CHECK(f.calls == 2 && f.motion.stamina == 1950);
        f.frame.position[1] += f.vault.y * .75;
        f.frame.position[2] += f.vault.z * .5;
        f.frame.speed        = .2f;
    }
    f.tick();
    CHECK(f.vault.finished && !f.vault.doing && f.vault.y == 0 && f.vault.z == 0);
    f.tick();
    f.tick();
    CHECK(!f.vault.doing && f.calls == 2);
    f.tick(true, 0);
    CHECK(f.vault.started && f.vault.type == Vault::Type::Left && f.motion.stamina == 1900);
    f.tick(); // ContinuableAction.tick first resets notDoingTick on an active tick.
    CHECK(f.vault.doingTick == 1);
    f.sprint.doing = false;
    f.tick();
    CHECK(f.vault.finished && f.vault.doingTick == 0);
    f.sprint.doing = true;
    f.tick();
    CHECK(!f.vault.doing);
    f.tick();
    CHECK(f.vault.started);
}

void testGates() {
    Fixture f;
    f.frame.dz = .05;
    f.tick();
    CHECK(!f.vault.doing && f.calls == 0);
    f.frame.dz = .2;
    f.tick(false);
    CHECK(!f.vault.doing && f.calls == 0);
    f.sprint.doing = false;
    f.tick();
    CHECK(!f.vault.doing && f.calls == 0);
    f.sprint.doing = true;
    for (auto flag :
         {&Input::enabled, &Input::standing, &Input::flying, &Input::fallFlying, &Input::inFluid, &Input::spectator}) {
        Fixture denied     = f;
        denied.input.*flag = !(denied.input.*flag);
        denied.tick();
        CHECK(!denied.vault.doing && denied.calls == 0);
    }
    f.motion.exhausted = true;
    f.tick();
    CHECK(!f.vault.doing && f.calls == 0);
    f.input.useStamina = false;
    f.motion.step(f.input);
    f.tick();
    CHECK(f.vault.started && f.motion.stamina == 2000);
    f.tick(false);
    CHECK(f.vault.finished && !f.vault.doing);
    Fixture invalid;
    invalid.frame.speed = std::numeric_limits<float>::quiet_NaN();
    invalid.tick();
    CHECK(invalid.calls == 0 && !invalid.vault.started);
    Fixture last;
    last.motion.stamina = 1;
    last.tick();
    CHECK(last.vault.started && last.motion.exhausted);
    last.tick();
    CHECK(last.vault.finished && last.motion.stamina == 0);
}

void testFastDurations() {
    struct Case {
        float speed;
        int   ticks;
    };
    constexpr Case cases[] = {
        {.8f,  7},
        {1.f,  6},
        {1.2f, 5},
        {1.5f, 5}
    };
    for (auto c : cases) {
        Fixture f;
        f.frame.speed = c.speed;
        f.frame.dx    = 2;
        f.frame.dz    = 1;
        f.wall.max[0] = 32;
        for (int tick = 0; tick < c.ticks; ++tick) {
            f.tick();
            CHECK(f.vault.doing && f.vault.duration == c.ticks && f.vault.type == Vault::Type::Right);
            CHECK(std::isfinite(f.vault.y));
        }
        f.tick();
        CHECK(f.vault.finished);
    }
}

void testYield() {
    Fixture f;
    f.tick();
    CHECK(f.vault.started && !f.vault.yielded);
    int const length = f.vault.duration;
    f.vault.yielded  = true; // The client sets this when a grab moves the player.
    for (int tick = 1; tick < length; ++tick) {
        f.tick();
        CHECK(f.vault.doing && f.vault.yielded && !f.vault.started);
    }
    f.tick();
    CHECK(f.vault.finished && !f.vault.doing);
    for (int tick = 0; tick < 8 && !f.vault.started; ++tick) f.tick();
    CHECK(f.vault.started && !f.vault.yielded);
}

void testStepSample() {
    StepSample sample;
    unsigned   tick = 0xfffffffeu; // the counter may wrap
    CHECK(sample.update(tick, {5, 64, 5}) == Vector{});
    for (int i = 1; i < 5; ++i) CHECK((sample.update(++tick, {5, 64, 5 + i * .25}) == Vector{0, 0, .25}));
    Fixture running;
    auto const& moved = sample.update(++tick, {5, 64, 6.25});
    running.frame.dx  = moved[0];
    running.frame.dz  = moved[2];
    running.tick();
    CHECK(running.vault.started);
    // A repeat, a missed tick, a teleport and bad input are not movement.
    CHECK(sample.update(tick, {5, 64, 6.5}) == Vector{});
    CHECK(sample.update(tick += 2, {5, 64, 6.75}) == Vector{});
    CHECK(sample.update(++tick, {5, 64, 99}) == Vector{});
    CHECK(sample.update(++tick, {5, std::numeric_limits<double>::quiet_NaN(), 99}) == Vector{});
    CHECK(sample.update(++tick, {5, 64, 99}) == Vector{});
    CHECK((sample.update(++tick, {5, 64, 98.5}) == Vector{0, 0, -.5}));
}
} // namespace

int main() {
    testGeometry();
    testTrajectory();
    testGates();
    testFastDurations();
    testYield();
    testStepSample();
    std::puts("PASS Vault terrain, duration, Java move points, cancellation and stamina gates");
}
