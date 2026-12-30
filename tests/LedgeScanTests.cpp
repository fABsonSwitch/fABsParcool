#include "../src/LedgeScan.h"

#include <array>
#include <cstdio>
#include <cstdlib>

namespace {
using Scan   = parcool::LedgeScan;
using Box    = Scan::Box;
using Vector = Scan::Vector;

void check(bool ok, int line) {
    if (ok) return;
    std::fprintf(stderr, "Ledge scan failed on line %d\n", line);
    std::exit(EXIT_FAILURE);
}
#define CHECK(expr) check((expr), __LINE__)
bool          near(double a, double b) { return std::abs(a - b) < 1.e-12; }
constexpr Box body{
    {-.3, 0,   -.3},
    {.3,  1.8, .3 }
};

void testDirections() {
    int cases = 0;
    for (int x : {-1, 0, 1})
        for (int z : {-1, 0, 1})
            for (bool corner : {false, true}) {
                if ((!x && !z) || (corner && (!x || !z))) continue;
                Scan::Direction d{x, z, corner};
                auto            slab = [](int sign) { return sign > 0 ? .4 : sign < 0 ? -1.4 : -.5; };
                Box             ledge{
                    {slab(x),     0, slab(z)    },
                    {slab(x) + 1, 2, slab(z) + 1}
                };
                int  queries = 0;
                auto state   = Scan::scan(
                    body,
                    d,
                    [&](Box const& b) {
                        ++queries;
                        CHECK(near(b.min[1], 0) && near(b.max[1], 2.25));
                        CHECK(near(b.min[0], x < 0 ? -.45 : -.3) && near(b.max[2], z > 0 ? .45 : .3));
                        return std::array{ledge};
                    },
                    [&](Vector const& p) {
                        CHECK(near(p[0], x * .45) && near(p[1], 1.9) && near(p[2], z * .45));
                        return .9f;
                    }
                );
                CHECK(queries == 1 && state && state->fullWall && near(state->yCollisionDistance, -.025));
                CHECK(state->direction.protrusion == corner);
                auto hand = state->handBoundingBox;
                CHECK(near(hand.min[1], 2.025) && near(hand.max[1], 2.25));
                CHECK(
                    near(
                        hand.min[0],
                        x < 0   ? -.45
                        : x > 0 ? 0
                                : -.3
                    )
                    && near(
                        hand.max[2],
                        z > 0   ? .45
                        : z < 0 ? 0
                                : .3
                    )
                );
                ++cases;
            }
    CHECK(cases == 12);
}

void testLimits() {
    Box ledge{
        {.4,  .6, -.5},
        {1.4, 2,  .5 }
    };
    Box roof{
        {.4,  2.25, -.5},
        {1.4, 3,    .5 }
    };
    std::optional<float> friction = .6f;
    int                  reads    = 0;
    auto                 scan     = [&]() {
        std::array boxes{ledge, roof};
        return Scan::scan(
            body,
            {1, 0},
            [&](Box) { return std::span<Box const>(boxes); },
            [&](Vector) {
                ++reads;
                return friction;
            }
        );
    };
    auto state = scan();
    CHECK(state && !state->fullWall && reads == 1);
    ledge.min[1] = .599;
    CHECK(scan()->fullWall);
    roof.min[1] = 2.24;
    CHECK(!scan());
    roof.min[1]  = 2.25;
    ledge.max[1] = 1.66;
    CHECK(!scan());
    ledge.max[1] = 1.67;
    CHECK(scan() && near(scan()->yCollisionDistance, -.355));
    ledge.max[1] = 2.025;
    CHECK(scan() && scan()->yCollisionDistance == 0.);
    ledge.max[1] = 2.026;
    CHECK(!scan());
    ledge.max[1] = 2.;
    ledge.min[1] = 1.81;
    CHECK(!scan()); // The hand can reach, but the body cannot.
    ledge.min[1] = 0;
    friction     = .98f;
    CHECK(!scan());
    friction.reset();
    CHECK(!scan());
    auto noQuery = [](Box) {
        std::abort();
        return std::span<Box const>{};
    };
    CHECK(!Scan::scan(body, {}, noQuery, [](Vector) { return 0.f; }));
    CHECK(!Scan::scan({}, {1, 0}, noQuery, [](Vector) { return 0.f; }));
}

void testAnimation() {
    Scan::HangState s{
        .direction = {0, 1},
        .fullWall  = true
    };
    auto a = Scan::animation(s, 135, {.1, 0, 0}, 0);
    CHECK(a.movementLeft == .2f && a.rightToWall == 1 && a.leftToWall == 0);
    a = Scan::animation(s, -135, {1.e-6, 0, 0}, a.movementLeft);
    CHECK(a.movementLeft == .2f && a.rightToWall == 0 && a.leftToWall == 1);
    a = Scan::animation(s, 180, {-.1, 0, 0}, a.movementLeft);
    CHECK(a.backToWall == 1 && a.movementLeft == 0);
    s.fullWall = false;
    a          = Scan::animation(s, 135, {.1, 0, 0}, .9f);
    CHECK(a.movementLeft == 1 && a.rightToWall == 0 && a.leftToWall == 0 && a.backToWall == 0);
}
} // namespace

int main() {
    testDirections();
    testLimits();
    testAnimation();
    std::puts("PASS Hang On ledge geometry, 12 directions, reach, clearance, grip and blend factors");
}
