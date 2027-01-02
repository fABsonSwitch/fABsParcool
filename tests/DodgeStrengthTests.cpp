#include "../src/Dodge.h"
#include "../src/DodgeStrength.h"

#include <cstdio>
#include <cstdlib>
#include <limits>

namespace {
using namespace parcool;
using Target = DodgeStrength::Target;

void check(bool success, int line) {
    if (success) return;
    std::fprintf(stderr, "Dodge strength check failed at line %d\n", line);
    std::exit(EXIT_FAILURE);
}
#define CHECK(test) check((test), __LINE__)

constexpr Target self{7, 0x1000, 0, 100};
constexpr Target at(int tick) { return {7, 0x1000, 0, tick}; }

// Java's rule for equal and stronger hits, with the ten-tick timer from the
// Bedrock log. That Bedrock also rejects equal hits is an assumption here.
struct Host {
    DodgeStrength strength;
    Target        now{self};
    float         health{20}, last{};
    int           timer{};

    float hit(float amount, bool dodging, bool bypass = false) {
        Dodge dodge;
        dodge.doing = dodging;
        bool const  blocked = dodge.protects(bypass);
        float const before = last, event = blocked ? 0.f : amount;
        int const   old    = timer;
        if (blocked) strength.block(now, amount, before, old);
        float dealt = 0;
        if (timer > 0) {
            if (!(event > last)) return 0;
            dealt = event - last;
        } else {
            dealt = event;
            timer = 10;
        }
        last    = event;
        health -= dealt;
        return dealt;
    }
    void tick(int count = 1) {
        while (count--) {
            ++now.tick;
            if (timer > 0) --timer;
            if (auto const value = strength.restore(now, health > 0, last, timer)) last = *value;
        }
    }
};

void laterHits() {
    struct Case { float first, second; int gap; float dealt; };
    for (auto const c : {Case{2, 2, 6, 0}, Case{3, 2, 6, 0}, Case{2, 3, 6, 1}, Case{2, 9, 1, 7},
                         Case{2, 2, 9, 0}, Case{2, 2, 10, 2}}) {
        Host host;
        CHECK(host.hit(c.first, true) == 0 && host.health == 20 && host.timer == 10);
        host.tick(c.gap);
        CHECK(host.hit(c.second, false) == c.dealt && host.health == 20 - c.dealt);
    }
    // Without Dodge nothing is remembered and nothing changes.
    Host host;
    CHECK(host.hit(2, false) == 2);
    host.tick(6);
    CHECK(host.last == 2 && host.hit(2, false) == 0 && host.hit(3, false) == 1);
}

void bypass() {
    // Dodge never blocks or remembers damage that ignores armour.
    Host host;
    CHECK(host.hit(4, true, true) == 4 && host.last == 4);
    host.tick();
    CHECK(host.last == 4 && host.health == 16);
    // A stronger one after a blocked hit still hurts. An equal one is
    // rejected by the hurt timer, as in Java.
    Host later;
    later.hit(2, true);
    later.tick();
    CHECK(later.hit(2, true, true) == 0 && later.hit(5, true, true) == 3);
}

void existingDamage() {
    DodgeStrength strength;
    // A timer that was already running belongs to an earlier real hit.
    strength.block(self, 5, 3, 6);
    CHECK(!strength.restore(at(101), true, 3, 5));
    strength.block(self, 5, 0, 6);
    CHECK(!strength.restore(at(101), true, 0, 5));
    // A real hit between the block and the next tick keeps its strength.
    Host host;
    host.hit(4, true);
    CHECK(host.hit(1, true, true) == 1);
    host.tick();
    CHECK(host.last == 1);
    // A hit cancelled by another mod starts no timer.
    strength.block(self, 2, 0, 0);
    CHECK(!strength.restore(at(101), true, 0, 0));
}

void sameTick() {
    for (bool const rising : {true, false}) {
        Host host;
        host.hit(rising ? 2.f : 5.f, true);
        host.hit(rising ? 5.f : 2.f, true);
        host.tick();
        CHECK(host.last == 5 && host.timer == 9 && host.health == 20);
    }
}

void otherTargets() {
    auto const armed = [] {
        DodgeStrength strength;
        strength.block(self, 2, 0, 0);
        return strength;
    };
    auto normal = armed();
    auto const value = normal.restore(at(101), true, 0, 9);
    CHECK(value && *value == 2);
    CHECK(!normal.restore(at(101), true, 0, 9)); // Only once.
    // Another player gets nothing and does not use up this one.
    auto other = armed();
    CHECK(!other.restore({8, 0x2000, 0, 101}, true, 0, 9));
    CHECK(!other.restore({8, 0x1000, 0, 101}, true, 0, 9));
    CHECK(other.restore(at(101), true, 0, 9).has_value());
    // Death, a new player object and a dimension change all drop it for good.
    auto dead = armed();
    CHECK(!dead.restore(at(101), false, 0, 9) && !dead.restore(at(101), true, 0, 9));
    auto respawned = armed();
    CHECK(!respawned.restore({7, 0x3000, 0, 101}, true, 0, 9) && !respawned.restore(at(101), true, 0, 9));
    auto travelled = armed();
    CHECK(!travelled.restore({7, 0x1000, 1, 101}, true, 0, 9) && !travelled.restore(at(101), true, 0, 9));
    auto cleared = armed();
    cleared.reset();
    CHECK(!cleared.restore(at(101), true, 0, 9));
    // Too late, or a tick count that went back.
    auto late = armed(), limit = armed(), back = armed();
    CHECK(limit.restore(at(102), true, 0, 8).has_value());
    CHECK(!late.restore(at(103), true, 0, 7));
    CHECK(!back.restore(at(99), true, 0, 9));
}

void badInput() {
    float const infinity = std::numeric_limits<float>::infinity();
    for (float const amount : {0.f, -1.f, infinity, std::numeric_limits<float>::quiet_NaN()}) {
        DodgeStrength strength;
        strength.block(self, amount, 0, 0);
        CHECK(!strength.restore(at(101), true, 0, 9));
    }
    DodgeStrength strength;
    strength.block({0, 0x1000, 0, 100}, 2, 0, 0);
    strength.block({7, 0, 0, 100}, 2, 0, 0);
    CHECK(!strength.restore({0, 0x1000, 0, 101}, true, 0, 9) && !strength.restore(at(101), true, 0, 9));
}
} // namespace

int main() {
    laterHits();
    bypass();
    existingDamage();
    sameTick();
    otherTargets();
    badInput();
    std::puts("Dodge strength tests passed");
}
