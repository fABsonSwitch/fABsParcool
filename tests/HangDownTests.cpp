#include "../src/HangDown.h"

#include <array>
#include <cstdio>
#include <cstdlib>

namespace {
using namespace parcool;
using Axis = HangDown::Axis;
using Box  = HangDown::Box;

void check(bool value, int line) {
    if (value) return;
    std::fprintf(stderr, "Hang Down failure at line %d\n", line);
    std::exit(EXIT_FAILURE);
}
#define CHECK(expr) check((expr), __LINE__)

void testScan() {
    for (int flags = 0; flags < 16; ++flags) {
        auto result   = HangDown::connected(flags & 1, flags & 2, flags & 4, flags & 8);
        auto expected = flags == 0 ? Axis::None : flags < 4 ? Axis::Z : flags % 4 == 0 ? Axis::X : Axis::None;
        CHECK(result == expected);
    }
    Box body{
        {-.55, 0,   .2},
        {.05,  1.8, .8}
    };
    Box rod{
        {-1, 2.4, .4},
        {0,  2.6, .6}
    };
    int  lookups = 0;
    auto scan    = [&](Axis axis) {
        return HangDown::scan(
            body,
            [&](Box b) {
                CHECK(std::abs(b.min[0] + .549) < 1.e-12 && b.max[1] == 2.8);
                return std::array{rod};
            },
            [&](int x, int y, int z) {
                ++lookups;
                CHECK(x == -1 && y == 2 && z == 0);
                return axis;
            }
        );
    };
    auto bar = scan(Axis::X);
    CHECK(bar && bar->axis == Axis::X && std::abs(bar->yCollideDist - .6) < 1.e-12);
    CHECK(!scan(Axis::None));
    rod.min[1] = 2.799999;
    rod.max[1] = 3.;
    CHECK(!scan(Axis::X));
    rod.min[1] = 2.4;
    rod.max[0] = -.5491;
    CHECK(!scan(Axis::X) && lookups == 2);
}

struct Trial {
    HangDown        h;
    Motion          m;
    Input           input;
    HangDown::Frame f{
        .feet  = {.3, 1, .4},
        .vy    = .2,
        .speed = .1f,
        .held  = true
    };
    std::optional<HangDown::Bar> bar   = HangDown::Bar{0, 3, 0, Axis::X, .2};
    int                          calls = 0;
    void                         tick() {
        h.step(input, m, f, [&]() {
            ++calls;
            return bar;
        });
    }
    Trial() {
        for (int i = 0; i < 6; ++i) tick();
        CHECK(!h.doing && calls == 0);
    }
};

void testHang() {
    Trial t;
    t.f.vy = -.20001;
    t.tick();
    CHECK(!t.h.doing && !t.calls);
    t.f.vy   = -.2;
    t.f.left = 1;
    t.tick();
    CHECK(t.h.doing && t.h.started && t.h.moving && t.calls == 1 && std::abs(t.h.angle) < 1.e-15);
    CHECK(t.h.x == .1f && std::abs(t.h.y - .11) < 1.e-12 && std::abs(t.h.z - .1) < 1.e-12);
    t.f.forward = 1;
    t.tick();
    CHECK(t.h.angularSpeed == (.02f / 1.8f) * .98f && t.h.angle == t.h.angularSpeed);
    CHECK(t.h.rotation(.5f) == t.h.angle * .5f && std::abs(t.h.speedAt(0)) < 1.e-15);
    t.bar->axis = Axis::Z;
    t.tick();
    CHECK(t.h.axis == Axis::Z && t.h.z == .1f && t.h.x == .2);
    t.tick();
    CHECK(t.h.angularSpeed == 0 && t.h.angle == 0);
    t.bar.reset();
    t.tick();
    CHECK(t.h.doing && !t.h.moving);
    t.tick();
    CHECK(t.h.finished && !t.h.doing && t.h.moving);
    t.tick();
    CHECK(t.h.moving);
    t.tick();
    CHECK(!t.h.moving);
    CHECK(t.m.stamina == 2000);
}

void testRelease() {
    for (double sign : {1., -1.}) {
        Trial t;
        t.f.delta[2] = .4 * sign;
        t.tick();
        CHECK(!t.h.jumpOff && std::abs(t.h.angularSpeed) > .15707964f);
        t.tick();
        CHECK(t.h.jumpOff);
        auto const   a     = t.h.angle;
        double const power = 2. * t.f.height * t.h.angularSpeed;
        t.f.jumpPressed    = true;
        for (int i = 0; i < 6; ++i) {
            t.tick();
            CHECK(t.h.finished == (i == 0) && t.h.moving && !t.h.doing);
            double const desired = std::sin(double(a)) + 1.5 * std::cos(double(a)) * power * ((i + 1) / 6.);
            CHECK(std::abs(t.h.z - desired) < 1.e-12);
        }
        t.f.jumpPressed = false;
        t.tick();
        CHECK(!t.h.doing && !t.h.moving);
        t.tick();
        CHECK(t.h.started && !t.h.jumpOff);
    }
    Trial t;
    t.f.delta[2] = .15;
    t.tick();
    double const end = std::sin(double(t.h.angle));
    t.f.held         = false;
    t.tick();
    CHECK(t.h.finished && !t.h.jumpOff && std::abs(t.h.z - .5 * end) < 1.e-12);
    t.f.feet[2] += t.h.z;
    t.tick();
    CHECK(t.h.moving && std::abs(t.h.z - .5 * end) < 1.e-12);
    t.tick();
    CHECK(!t.h.moving);
}

void testGates() {
    Trial t;
    t.input.standing = false;
    t.tick();
    CHECK(!t.h.doing);
    t.f.crouching = true;
    t.f.height    = 1.5f;
    t.f.delta[2]  = 10;
    t.tick();
    CHECK(t.h.started && t.h.angle == 2.3561945f && t.h.angularSpeed == 0);
    t.input.enabled = false;
    t.tick();
    CHECK(t.h.finished && !t.h.moving);
    for (auto flag :
         {&Input::enabled, &Input::onGround, &Input::inFluid, &Input::flying, &Input::fallFlying, &Input::spectator}) {
        Trial blocked;
        blocked.input.*flag = !(blocked.input.*flag);
        blocked.tick();
        CHECK(!blocked.h.doing && !blocked.calls);
    }
    Trial p;
    p.m.exhausted = true;
    p.tick();
    p.m.exhausted = false;
    p.f.allowed   = false;
    p.tick();
    p.f.allowed = true;
    p.f.blocked = true;
    p.tick();
    CHECK(!p.h.doing && !p.calls);
}
} // namespace

int main() {
    testScan();
    testHang();
    testRelease();
    testGates();
    std::puts("PASS Hang Down bar geometry, timing, swing, both release paths and eligibility");
}
