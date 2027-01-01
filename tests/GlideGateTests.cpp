#include "../src/GlideGate.h"

#include <cstdio>
#include <cstdlib>

namespace {
int checks{};
void check(bool ok, int line) {
    ++checks;
    if (ok) return;
    std::fprintf(stderr, "Glide check failed, line %d\n", line);
    std::exit(1);
}
#define CHECK(test) check((test), __LINE__)
} // namespace

int main() {
    using parcool::GlideGate;
    GlideGate gate;
    CHECK(!gate.client(true) && !gate.host(true)); // normal flight
    gate.blocked = true;
    CHECK(!gate.client(true) && !gate.host(true)); // already open

    // The jump that ends the action must not open a glider on either side.
    for (int late = 0; late < 3; ++late) {
        gate         = {};
        gate.blocked = true;
        CHECK(!gate.client(false) && !gate.host(false));
        CHECK(gate.client(true));
        gate.blocked = false;
        for (int i = 0; i < late; ++i) CHECK(!gate.host(false));
        CHECK(gate.host(true));
    }
    // A second jump opens it, even while the host still remembers the refusal.
    CHECK(!gate.client(false));
    CHECK(!gate.client(true) && !gate.host(true));

    // The memory runs out. Never fight the game for ever.
    gate         = {};
    gate.blocked = true;
    CHECK(gate.client(true));
    gate.blocked = false;
    for (int i = 0; i < GlideGate::hostTicks; ++i) CHECK(gate.host(true));
    CHECK(!gate.host(true));
    std::printf("PASS %d glide gate checks\n", checks);
}
