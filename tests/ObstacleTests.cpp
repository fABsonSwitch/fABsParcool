#include "../src/Obstacle.h"
#include "../src/TrickJump.h"

#include <cstdio>
#include <cstdlib>
#include <limits>

namespace {
using namespace parcool::obstacle;
using parcool::TrickJump;

void check(bool success, int line) {
    if (success) return;
    std::fprintf(stderr, "Obstacle check failed at line %d\n", line);
    std::exit(EXIT_FAILURE);
}
#define CHECK(test) check((test), __LINE__)

constexpr Box player{{-.3, 0., -.3}, {.3, 1.8, .3}};
constexpr Box body = player.inset(TrickJump::inset);
constexpr Box unit{{0., 0., 0.}, {1., 1., 1.}};

bool near(double a, double b) { return std::abs(a - b) < 1.e-9; }

bool trick(double yaw, std::span<Box const> shapes) {
    auto const delta = horizontal(yaw, TrickJump::sweepLength);
    auto const move = sweep(body, delta, shapes);
    return TrickJump::isPathClear(delta[0], delta[2], move[0], move[2]);
}

void directions() {
    CHECK(near(body.min[0], -.2) && near(body.max[2], .2));
    CHECK(near(body.min[1], .1) && near(body.max[1], 1.7));
    CHECK(!player.inset(.31).valid());
    Box corrupt = unit;
    corrupt.min[0] = std::numeric_limits<double>::quiet_NaN();
    CHECK(!corrupt.valid());
    auto const bounds = body.sweptBounds({-1., 2., 3.});
    CHECK(near(bounds.min[0], -1.2) && near(bounds.max[0], .2));
    CHECK(near(bounds.min[1], .1) && near(bounds.max[1], 3.7));
    CHECK(near(bounds.min[2], -.2) && near(bounds.max[2], 3.2));
    Box const front[] = {{{-1., 0., 2.}, {1., 1., 3.}}};
    Box const left[]  = {{{-3., 0., -1.}, {-2., 1., 1.}}};
    CHECK(!trick(0., front) && trick(180., front));
    CHECK(!trick(90., left) && trick(-90., left));
    CHECK(trick(90., front) && trick(0., left));
    CHECK(trick(-45., {}));
}

void geometry() {
    Box const gap[] = {
        {{-1., -1., -1.}, {1., .1, 4.}}, {{-1., 1.7, -1.}, {1., 2., 4.}},
        {{-1., 0., 1.}, {-.2, 2., 4.}}, {{.2, 0., 1.}, {1., 2., 4.}}
    };
    CHECK(trick(0., gap));
    Box const narrow[] = {{{.199, 0., 1.}, {1., 2., 2.}}};
    Box const ceiling[] = {{{-1., 1.5, 1.}, {1., 2., 2.}}};
    Box const step[] = {{{-1., 0., 1.}, {1., .5, 2.}}};
    CHECK(!trick(0., narrow) && !trick(0., ceiling) && !trick(0., step));
    Box const grazing[] = {{{-1., 0., 3.69995}, {1., 2., 4.}}};
    Box const blocked[] = {{{-1., 0., 3.69989}, {1., 2., 4.}}};
    CHECK(trick(0., grazing) && !trick(0., blocked));
    Box const farFirst[] = {
        {{-1., 0., 3.}, {1., 2., 4.}}, {{-1., 0., 1.5}, {1., 1., 1.6}}
    };
    CHECK(near(sweep(body, {0., 0., 3.5}, farFirst)[2], 1.3));
}

void axes() {
    Box const floor[] = {{{-3., -1., -3.}, {3., 0., 3.}}};
    CHECK(near(sweep(body, {0., -4., 0.}, floor)[1], -.1));
    CHECK(near(sweep(body, {0., 4., 0.}, floor)[1], 4.));
    Box const side[] = {{{2., 0., 0.}, {3., 1., 1.}}};
    // Vertical clipping and translation happen before horizontal movement.
    CHECK(near(sweep(unit, {3., 1., 0.}, side)[0], 3.));
    CHECK(near(sweep(unit, {3., .99, 0.}, side)[0], 1.));
    // Larger horizontal displacement first, with X first on a tie.
    CHECK(near(sweep(unit, {2., 2., 3.}, side)[0], 2.));
    CHECK(near(sweep(unit, {2., 0., 3.}, side)[0], 2.));
    CHECK(near(sweep(unit, {2., 0., 2.}, side)[0], 1.));
    Box const corner[] = {{{2., 0., 2.}, {3., 1., 3.}}};
    auto const xFirst = sweep(unit, {2., 0., 2.}, corner);
    CHECK(near(xFirst[0], 2.) && near(xFirst[2], 1.));
    auto const zFirst = sweep(unit, {2., 0., 2.5}, corner);
    CHECK(near(zFirst[0], 1.) && near(zFirst[2], 2.5));
    Box const behind[] = {{{-3., 0., 0.}, {-2., 1., 1.}}};
    CHECK(near(sweep(unit, {-4., 0., 0.}, behind)[0], -2.));
    CHECK(near(sweep(unit, {4., 0., 0.}, behind)[0], 4.));
    Box const touching[] = {{{1., 0., 0.}, {2., 1., 1.}}};
    CHECK(sweep(unit, {2., 0., 0.}, touching)[0] == 0.);
    CHECK(sweep(unit, {0., 0., 2.}, touching)[2] == 2.);
}
} // namespace

int main() {
    directions();
    geometry();
    axes();
    std::puts("PASS obstacle sweep: yaw, inset, bounds, slabs, headroom, corners, axis order, ground, tolerance.");
}
