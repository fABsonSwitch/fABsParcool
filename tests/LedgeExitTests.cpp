#include "../src/LedgeExit.h"

#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <limits>

namespace {
using Exit = parcool::LedgeExit;
using Type = Exit::Type;
using Box = Exit::Box;
using Vector = Exit::Vector;
using Direction = parcool::Wall::Direction;

constexpr Direction wall{1, 0};
constexpr Box hand{{1.8, 4., 2.7}, {2.2, 4.25, 3.3}};
constexpr Box body{{.7, 2., .6}, {1.3, 3.8, 1.4}};
constexpr Vector feet{1., 2., 1.};
constexpr Vector incoming{.25, -.1, -.3};

void check(bool ok, int line) {
    if (ok) return;
    std::fprintf(stderr, "Ledge exit failed at line %d\n", line);
    std::exit(EXIT_FAILURE);
}
#define CHECK(test) check((test), __LINE__)

bool near(Vector a, Vector b) {
    for (int n = 0; n < 3; ++n)
        if (std::abs(a[n] - b[n]) > 1.e-6) return false;
    return true;
}

void selection() {
    CHECK(!Exit::wantsCastaway(wall, {1., 0., 0.}, false));
    CHECK(!Exit::wantsCastaway(wall, {.98, 0., 0.}, true));
    CHECK(Exit::wantsCastaway(wall, {.98001, 0., 0.}, true));
    CHECK(Exit::wantsCastaway({-1, -1}, {-.707107, 0., -.707107}, true));
    CHECK(!Exit::wantsCastaway({-1, -1}, {-1., 0., 0.}, true));
    for (int open : {0, 1, 2}) {
        for (bool crawl : {false, true}) {
            int calls = 0;
            Exit action;
            CHECK(action.select(false, wall, hand, body, feet, crawl, [&](Box const& box) {
                ++calls;
                CHECK(near(box.min, {1.64, 4., 2.52}));
                CHECK(near(box.max, {2.36, calls == 1 ? 5.94994 : 4.9, 3.48}));
                return calls == open;
            }));
            auto const expected = open == 1 ? Type::Climb : open == 2 && crawl ? Type::Swooce : Type::Jump;
            CHECK(action.type == expected && calls == (open == 1 ? 1 : 2));
            CHECK(action.duration == (expected == Type::Jump ? 3 : 10));
            CHECK(near(action.destination, {2., 4., 3.}) && action.start == feet);
            CHECK(!action.active(-1) && action.active(0) && action.active(action.duration));
            CHECK(!action.active(action.duration + 1));
            for (int n = 0; n <= 11; ++n)
                CHECK(action.swimPose(n) == (expected == Type::Swooce && n >= 4 && n <= 10));
            CHECK(action.point(0) == feet);
            CHECK(near(action.point(3), {1., 2.216, 1.}));
            CHECK(action.velocity(3, feet, incoming) == incoming);
            if (expected == Type::Jump) {
                CHECK(near(action.velocity(4, {0., 3.1, 0.}, incoming), {.25, .4, -.3}));
                CHECK(near(action.stopVelocity({0., 5.1, 0.}, incoming, .125), {.25, .5, -.3}));
                CHECK(action.velocity(5, feet, incoming) == incoming);
            } else {
                CHECK(near(action.point(5), {1., 3., 1.}));
                CHECK(near(action.point(7), {1., 3.784, 1.}));
                CHECK(near(action.point(8), {1.68, 4.0425, 2.36}));
                CHECK(near(action.point(10), {2., 4.0625, 3.}));
                CHECK(action.velocity(11, feet, incoming) == incoming);
            }
        }
    }
}

void castaway() {
    Exit action;
    int calls = 0;
    auto clearance = [&](Box const& box) {
        CHECK(near(box.min, {.8, .1, .7}));
        CHECK(near(box.max, {1.2, 3.7, 1.3}));
        return ++calls == 1;
    };
    CHECK(action.select(true, {1, -1}, hand, body, feet, false, clearance));
    CHECK(action.type == Type::Castaway && action.duration == 14);
    CHECK(action.active(14) && !action.active(15) && !action.swimPose(4));
    CHECK(near(action.velocity(0, feet, incoming), {.143933983, .3, -.193933983}));
    CHECK(action.velocity(1, feet, incoming) == incoming);
    CHECK(action.velocity(15, feet, incoming) == incoming);
    CHECK(!action.select(true, wall, hand, body, feet, true, clearance));
    CHECK(calls == 2 && action.type == Type::None && !action.active(0));
    CHECK(!action.select(false, {}, hand, body, feet, true, clearance));
    CHECK(!action.select(false, wall, {}, body, feet, true, clearance));
    CHECK(!action.select(false, wall, hand, body, {0., std::numeric_limits<double>::infinity(), 0.}, true, clearance));
    CHECK(calls == 2);
}
} // namespace

int main() {
    selection();
    castaway();
    std::puts("PASS ClimbUp and Castaway selection, clearance, durations, swim pose, cubic targets and velocity.");
}
