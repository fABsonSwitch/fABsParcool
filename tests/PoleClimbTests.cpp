#include "../src/PoleClimb.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>

using namespace parcool;
using Block = PoleClimb::Block;
using Kind = PoleClimb::Kind;

static void check(bool ok, int line) {
    if (!ok) {
        std::fprintf(stderr, "Pole Climb check failed at line %d\n", line);
        std::exit(EXIT_FAILURE);
    }
}
#define CHECK(test) check((test), __LINE__)
static bool nearValue(double actual, double expected) { return std::abs(actual - expected) < 1e-9; }

struct Fixture {
    PoleClimb p;
    Input in;
    Motion motion;
    PoleClimb::Frame f{{0, 1}, {-.8, 5.94, -.34}, .4, 0, 1, 0, .6f, 1.8f, true, true};
    Block bottom{Kind::Cross}, top{Kind::Cross};
    int calls{};
    bool tick() {
        calls = 0;
        return p.step(in, motion, f, [&](int x, int y, int z) {
            ++calls;
            if (f.direction.z == 1) CHECK(x == -1 && z == 0);
            return y == 6 ? bottom : y == 7 ? top : Block{};
        });
    }
    bool start() {
        CHECK(!tick() && !calls);
        CHECK(!tick() && !calls);
        return tick();
    }
};

int main() {
    Fixture a;
    a.in.onGround = true;
    CHECK(a.start() && a.calls == 2 && a.p.started && !a.p.finished);
    CHECK(a.motion.stamina == 1999 && a.p.direction.z == 1);
    CHECK(nearValue(a.p.target[0], -.65) && nearValue(a.p.target[1], 6.06) && nearValue(a.p.target[2], -.33));
    a.in.onGround = false;
    a.f.yaw = 180;
    a.f.velocityY = -1;
    CHECK(a.tick() && !a.p.started && a.motion.stamina == 1998);
    CHECK(nearValue(a.p.target[1], 5.82)); // Looking away while continuing descends.
    a.f.direction = {1, 0};
    a.f.left = 1;
    a.f.forward = 0;
    a.f.yaw = 0;
    CHECK(a.tick() && a.p.direction.x == 1 && nearValue(a.p.target[1], 6.06));
    CHECK(nearValue(a.p.target[0], -.79) && nearValue(a.p.target[2], -.42));
    a.f.left = 0;
    CHECK(a.tick() && nearValue(a.p.target[1], 5.94));
    a.f.held = false;
    CHECK(!a.tick() && a.p.finished && !a.calls && a.motion.stamina == 1996);
    a.f.held = true;
    a.f.yaw = -90;
    a.f.velocityY = -.4;
    CHECK(a.start() && a.p.started);
    a.f.leftWall = true;
    CHECK(!a.tick() && a.p.finished);
    a.f.leftWall = false;
    for (int i = 0; i < 3; ++i) CHECK(!a.tick() && !a.p.finished && !a.calls);
    CHECK(a.tick());
    a.p.reset();
    CHECK(!a.p.doing && !a.p.started && !a.p.direction && !a.tick());

    // All combinations of cross connections, both axes and signs.
    for (int axis = 0; axis < 2; ++axis) {
        for (int sign = -1; sign <= 1; sign += 2) {
            for (int mask = 0; mask < 16; ++mask) {
                Fixture b;
                b.f.direction = {axis ? 0 : sign, axis ? sign : 0};
                b.f.yaw = axis ? (sign > 0 ? 0.f : 180.f) : -90.f * sign;
                b.top = {Kind::Cross, bool(mask & 1), bool(mask & 2), bool(mask & 4), bool(mask & 8)};
                int const nearArm = (axis ? 4 : 1) * (sign > 0 ? 2 : 1);
                CHECK(b.start() == (!(mask & nearArm) && (mask & 3) != 3 && (mask & 12) != 12));
            }
        }
    }
    Fixture c;
    c.top = c.bottom = {Kind::VerticalChain};
    CHECK(c.start());
    c.top = {Kind::Cross};
    CHECK(!c.tick() && c.p.finished);
    c.top = {};
    CHECK(!c.start());
    c.f.height = 1.f;
    CHECK(c.tick() && c.calls == 1);
    c.f.height = 1.001f;
    CHECK(!c.tick() && c.calls == 2);
    c.bottom = {};
    CHECK(!c.start() && c.calls == 1);

    Fixture d;
    d.f.velocityY = .400001;
    CHECK(!d.start() && !d.calls);
    d.f.velocityY = 0;
    d.f.yaw = 45;
    CHECK(!d.tick() && !d.calls); // 1 / (double)sqrt(2f) is slightly larger than cos(45°).
    d.f.yaw = 44.99f;
    d.f.direction = {1, 1};
    CHECK(!d.tick() && !d.calls);
    d.f.direction = {0, 1, true};
    CHECK(!d.tick() && !d.calls);
    d.f.direction = {0, 1};
    d.motion.stamina = 1;
    CHECK(d.tick() && d.motion.exhausted);
    CHECK(!d.tick() && d.p.finished && !d.calls);

    Fixture e;
    e.in.useStamina = false;
    CHECK(e.start() && e.motion.stamina == Motion::maxStamina);
    e.f.allowed = false;
    CHECK(!e.tick() && e.p.finished && !e.calls);
    e.f.allowed = true;
    e.in.standing = false;
    CHECK(!e.start());
    e.in.standing = true;
    e.in.inFluid = true;
    CHECK(!e.tick());
    e.in.inFluid = false;
    e.in.fallFlying = true;
    CHECK(!e.tick());
    e.in.fallFlying = false;
    e.f.feet[0] = std::numeric_limits<double>::quiet_NaN();
    CHECK(!e.tick() && !e.calls);
    e.f.feet[0] = -1e30;
    CHECK(!e.tick() && !e.calls);
    std::puts("Pole Climb checks passed");
}
