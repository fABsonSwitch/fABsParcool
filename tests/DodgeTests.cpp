#include "../src/Dodge.h"
#include "../src/DodgeEdge.h"

#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <limits>

namespace {
using namespace parcool;

void check(bool success, int line) {
    if (success) return;
    std::fprintf(stderr, "Dodge check failed at line %d\n", line);
    std::exit(EXIT_FAILURE);
}
#define CHECK(test) check((test), __LINE__)

struct Trial {
    Input input{.onGround = true};
    Motion motion;
    Dodge action;
    void tick(bool held, float forward = 1.f, float left = 0.f, float yaw = 0.f, float speed = .1f,
              bool allowed = true, bool combat = false) {
        action.step(input, motion, held, forward, left, yaw, speed, allowed, combat);
    }
    Trial() { tick(false); tick(false); }
};

void directions() {
    using enum Dodge::Animation;
    constexpr double tolerance = 1.e-6;
    for (int f : {-1, 0, 1}) {
        for (int l : {-1, 0, 1}) {
            Trial t;
            auto& a = t.action;
            t.tick(true, float(f), float(l));
            if (f == 0 && l == 0) {
                CHECK(!a.doing && !a.started && t.motion.stamina == 2000);
                continue;
            }
            double const scale = (.1 / (1. - .91 * .6)) / std::sqrt(f * f + l * l);
            CHECK(std::abs(a.x - l * scale) < tolerance && std::abs(a.z - f * scale) < tolerance);
            CHECK(a.animation == (f > 0 ? Front : f < 0 ? Back : l > 0 ? Left : Right));
            CHECK(a.startedYaw == (!f || !l ? 0 : f > 0 ? -45 * l : l > 0 ? -315 : -45));
        }
    }
    Trial turn;
    turn.tick(true, 1.f, 0.f, 90.f);
    CHECK(turn.action.x < -.22 && std::abs(turn.action.z) < tolerance);
    auto const x = turn.action.x, z = turn.action.z;
    turn.tick(false, 0.f, -1.f, -90.f, .4f);
    CHECK(turn.action.x == x && turn.action.z == z && turn.action.startedYaw == 90.f);
}

void logicalKeys() {
    for (int flags=0; flags<16; ++flags) {
        bool const up=flags&1, down=flags&2, l=flags&4, r=flags&8;
        for (float moveForward : {0.f, .75f, -.75f}) for (float moveLeft : {0.f, .25f, -.25f}) {
            auto const input=DodgeDirection::sample(up,down,l,r,moveForward,moveLeft);
            float const f=flags ? float(up-down) : moveForward;
            float const side=flags ? float(l-r) : moveLeft;
            CHECK(input.forward==f && input.left==side);
            Trial t;
            t.tick(true,input.forward,input.left);
            CHECK(t.action.started==(f!=0 || side!=0));
            CHECK(t.motion.stamina==(t.action.started ? 1950 : 2000));
            if (t.action.started) {
                using enum Dodge::Animation;
                CHECK(t.action.animation==(f>0 ? Front : f<0 ? Back : side>0 ? Left : Right));
            }
        }
    }
}

void durationAndCost() {
    Trial t;
    for (int n = 0; n < 12; ++n) {
        t.tick(true);
        CHECK(t.action.doingTick == n && t.action.doing && !t.action.finished && t.action.started == (n == 0));
        CHECK(!t.action.protects(true) && t.action.protects(false) == (n < 7));
        CHECK(t.motion.stamina == 1950);
    }
    t.tick(true);
    CHECK(t.action.finished && !t.action.doing && !t.action.protects(false) && !t.action.x && !t.action.z);
    for (int n = 0; n < 20; ++n) t.tick(true);
    CHECK(!t.action.doing && t.motion.stamina == 1950);
    t.tick(false);
    t.tick(true);
    CHECK(t.action.started && t.motion.stamina == 1900);
    t.action.reset();
    t.tick(true);
    t.tick(false);
    CHECK(!t.action.doing);
    t.tick(true);
    CHECK(t.action.started);
    Trial tired;
    tired.motion.stamina = 20;
    tired.tick(true);
    CHECK(tired.action.started && tired.motion.exhausted && !tired.motion.stamina);
    tired.tick(false);
    CHECK(tired.action.finished);
    for (bool creative : {false, true}) {
        Trial free;
        free.input.useStamina = creative;
        free.input.infinite = creative;
        free.tick(true);
        CHECK(free.action.started && free.motion.stamina == 2000);
    }
}

void gates() {
    for (auto field : {&Input::onGround, &Input::standing, &Input::enabled, &Input::inFluid, &Input::spectator,
                       &Input::flying, &Input::fallFlying}) {
        Trial t;
        t.input.*field = !(t.input.*field);
        t.tick(true);
        CHECK(!t.action.started && t.motion.stamina == 2000);
        t.input.*field = !(t.input.*field);
        t.tick(true);
        CHECK(!t.action.started);
        t.tick(false);
        t.tick(true);
        CHECK(t.action.started);
        t.input.*field = !(t.input.*field);
        t.tick(false);
        CHECK(t.action.finished);
    }
    Trial t;
    t.tick(true, 1, 0, 0, .1f, false);
    CHECK(!t.action.doing);
    t.tick(false);
    t.tick(true, 1, 0, 0, .1f, true, true);
    CHECK(!t.action.doing && t.motion.stamina == 2000);
    t.tick(true);
    CHECK(!t.action.doing);
    t.tick(false);
    t.tick(true);
    t.tick(false, 0, 0, 0, .1f, true, true);
    CHECK(t.action.finished && t.motion.stamina == 1950);
    Trial bad;
    bad.tick(true, 1, 0, std::numeric_limits<float>::quiet_NaN());
    CHECK(!bad.action.doing && bad.motion.stamina == 2000);
}

void edges() {
    auto const straight = dodge::limitToEdge(.22f, -.3f, [](float, float) { return true; });
    CHECK(straight.x == .22f && straight.z == -.3f);
    auto const lip = dodge::limitToEdge(-.22f, .3f, [](float x, float) { return x >= -.1f; });
    CHECK(lip.x >= -.1f && lip.x < -.05f && lip.z == .3f);
    auto const diagonal = dodge::limitToEdge(.22f, .22f, [](float x, float z) { return x + z <= .25f; });
    CHECK(diagonal.x > .1f && diagonal.x == diagonal.z && diagonal.x + diagonal.z <= .25f);
    auto const air = dodge::limitToEdge(.2f, -.2f, [](float, float) { return false; });
    CHECK(!air.x && !air.z);
}
} // namespace

int main() {
    directions();
    logicalKeys();
    durationAndCost();
    gates();
    edges();
    std::puts("PASS Dodge direction, 12 ticks, 7 protected ticks, one cost, held key, combat, gates and edge limits.");
}
