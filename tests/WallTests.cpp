#include "../src/Wall.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {
using namespace parcool;

void check(bool passed, int line) {
    if (passed) return;
    std::fprintf(stderr, "Wall check failed at %d\n", line);
    std::exit(EXIT_FAILURE);
}
#define CHECK(condition) check((condition), __LINE__)
bool near(double actual, double expected) { return std::abs(actual - expected) < 1.e-12; }

struct PlayerState {
    Wall        wall;
    Motion      motion;
    Input       input;
    SuperSprint sprint{.doing = true};
    Wall::Frame data{
        .direction           = {1, 0},
        .velocity            = {.1, .6, -.3},
        .look                = {1, .2, 0},
        .yaw                 = -30,
        .headYaw             = -15,
        .pitch               = -15,
        .friction            = .9f,
        .horizontalCollision = true
    };
    int  calls = 0;
    void tick(bool down, bool takeoff = false, bool jump = true, bool run = false, bool blocked = false) {
        wall.step(input, motion, sprint, down, takeoff, jump, run, blocked, [&](bool) {
            ++calls;
            return data;
        });
    }
    PlayerState() {
        input.onGround = true;
        tick(false);
        input.onGround = false;
    }
    void air(int ticks) {
        for (int i = 0; i < ticks; ++i) tick(false);
    }
    void attemptRun(int ticks, bool blocked = false) {
        for (int i = 1; i < ticks; ++i) tick(true, i == 1, false, false);
        tick(true, ticks == 1, false, true, blocked);
    }
};

void testAllWallDirections() {
    // InteractingWallDirection.getAdjacentWall, supplied 4.0.2.0 JAR.
    // The low nibble is +x,-x,+z,-z, the high nibble ++,--,+-,-+.
    constexpr Wall::Direction axes[] = {
        {},
        {1, 0},
        {-1, 0},
        {},
        {0, 1},
        {1, 1},
        {-1, 1},
        {0, 1},
        {0, -1},
        {1, -1},
        {-1, -1},
        {0, -1},
        {},
        {1, 0},
        {-1, 0},
        {}
    };
    constexpr Wall::Direction corners[] = {
        {},
        {1, 1},
        {-1, -1},
        {},
        {1, -1},
        {1, 1},
        {-1, -1},
        {1, -1},
        {-1, 1},
        {1, 1},
        {-1, -1},
        {-1, 1},
        {},
        {1, 1},
        {-1, -1},
        {}
    };
    for (unsigned mask = 0; mask < 256; ++mask) {
        auto hit = [&](obstacle::Box const& b) {
            int const a   = int(b.max[0] > .4) - int(b.min[0] < -.4);
            int const c   = int(b.max[2] > .4) - int(b.min[2] < -.4);
            int const bit = a == 1  ? (c == 1    ? 4
                                       : c == -1 ? 6
                                                 : 0)
                          : a == -1 ? (c == 1    ? 7
                                       : c == -1 ? 5
                                                 : 1)
                          : c == 1  ? 2
                                    : 3;
            return bool(mask & (1u << bit));
        };
        auto d = Wall::adjacent(
            {
                {-.3, 0,   -.3},
                {.3,  1.8, .3 }
        },
            hit
        );
        auto expected = axes[mask & 15];
        if (!expected) {
            expected            = corners[mask >> 4];
            expected.protrusion = bool(expected);
        }
        CHECK(d.x == expected.x && d.z == expected.z && d.protrusion == expected.protrusion);
    }
}

void testJump() {
    PlayerState p;
    p.air(3);
    p.tick(true);
    CHECK(p.calls == 0 && !p.wall.jumped);
    p.tick(true);
    CHECK(p.calls == 0); // Holding since takeoff isn't a fresh press.
    p.tick(false);
    p.tick(true);
    CHECK(p.wall.jumped && p.wall.mirrored && p.motion.stamina == 1950);
    CHECK(
        near(p.wall.x, -.04944144303409301) && near(p.wall.y, 1.004302168932217) && near(p.wall.z, -.19012303874862008)
    );
    p.tick(false);
    p.data.friction = .98f;
    p.tick(true);
    CHECK(p.wall.jumped && near(p.wall.y, .5021510844661085));
    p.tick(false);
    p.data.velocity[1] = -.2;
    p.data.headYaw     = -30;
    p.tick(true);
    CHECK(p.wall.jumped && near(p.wall.x, -.07687650037969762) && near(p.wall.y, .20215108446610844));
    p.tick(false);
    p.data.yaw = -45.f;
    p.tick(true);
    CHECK(!p.wall.jumped);
    p.tick(false);
    p.data.direction   = {1, 1};
    p.data.yaw         = 45;
    p.data.headYaw     = 60;
    p.data.pitch       = -80;
    p.data.velocity[1] = .6;
    p.data.friction    = .6f;
    p.tick(true);
    CHECK(p.wall.jumped && near(p.wall.x, -.021318928461720857) && near(p.wall.z, -.32169164632639397));
    p.tick(false);
    p.data.direction = {-1, -1};
    p.data.yaw       = -45;
    p.tick(true);
    CHECK(p.wall.jumped && !p.wall.mirrored);
}

void testRun() {
    for (int ticks = 1; ticks < 15; ++ticks) {
        PlayerState p;
        p.attemptRun(ticks);
        bool expected = ticks >= 4 && ticks <= 12;
        CHECK(p.wall.ran == expected && p.calls == int(expected));
        if (expected) {
            CHECK(p.motion.stamina == 1950 && near(p.wall.y, .43474129119214455));
            CHECK(p.wall.x == .1 && p.wall.z == -.3);
        }
    }
    for (int since : {19, 20}) {
        PlayerState p;
        p.data.clearAbove = false;
        p.attemptRun(4);
        CHECK(p.wall.ran && near(p.wall.y, .6148170301275218));
        p.air(since - 4);
        p.data.friction = .98f;
        p.attemptRun(4);
        CHECK(p.wall.ran == (since == 20));
        if (p.wall.ran) CHECK(near(p.wall.y, .3074085150637609));
    }
    PlayerState p;
    auto const  high = p.data.elevated(
        {
            {-.3, 0,   -.3},
            {.3,  1.8, .3 }
    },
        .6f
    );
    CHECK(near(high.min[0], -.3 + .6f * .5) && near(high.min[1], 3. * double(.42f * .42f) / (.08 * 2.1)));
    for (int test = 0; test < 8; ++test) {
        PlayerState q;
        switch (test) {
        case 0:
            q.data.horizontalCollision = false;
            break;
        case 1:
            q.data.look[1] = 0.;
            break;
        case 2:
            q.data.look[2] = 1.;
            break;
        case 3:
            q.data.gravity = 0.;
            break;
        case 4:
            q.sprint.doing = false;
            break;
        case 5:
            q.data.loaded = false;
            break;
        case 6:
            q.data.direction = {};
            break;
        default:
            break;
        }
        q.attemptRun(6, test == 7);
        CHECK(!q.wall.ran && q.motion.stamina == 2000);
    }
}

void testGates() {
    for (auto flag :
         {&Input::enabled,
          &Input::standing,
          &Input::onGround,
          &Input::inFluid,
          &Input::fallFlying,
          &Input::spectator,
          &Input::flying}) {
        PlayerState p;
        p.air(4);
        p.input.*flag = !(p.input.*flag);
        p.tick(true, false, true, true);
        CHECK(!p.wall.jumped && !p.wall.ran && p.calls == 0);
    }
    PlayerState p;
    p.air(4);
    p.motion.stamina = 10;
    p.tick(true);
    CHECK(p.wall.jumped && p.motion.exhausted);
    p.tick(false);
    p.tick(true);
    CHECK(!p.wall.jumped && p.calls == 1);
    p.input.useStamina = false;
    p.motion.step(p.input);
    p.tick(false);
    p.tick(true);
    CHECK(p.wall.jumped && p.motion.stamina == 2000);
    p.wall.reset();
    CHECK(!p.wall.jumped && !p.wall.ran && p.wall.y == 0);
}
} // namespace

int main() {
    testAllWallDirections();
    testJump();
    testRun();
    testGates();
    std::puts("PASS 256 wall masks, jump and run velocities, input timing, cooldown and stamina");
}
