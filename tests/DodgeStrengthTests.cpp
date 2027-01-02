#include "../src/Dodge.h"
#include "../src/DodgeStrength.h"

#include <cmath>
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

// Bedrock's hurt timer as logged in game: equal hits are rejected before the
// event. A stronger one passes only its extra damage, with the old timer still
// running, and the engine then adds the damage left by the event to last.
struct Host {
    DodgeStrength strength;
    Target        now{self};
    float         health{20}, last{};
    int           timer{};

    float hit(float amount, bool dodging, bool bypass = false) {
        Dodge dodge;
        dodge.doing = dodging;
        bool const  blocked = dodge.protects(bypass);
        if (timer > 0 && !(amount > last)) return 0;
        float const extra = timer > 0 ? amount - last : amount;
        if (blocked) strength.block(now, extra, last, timer);
        float const dealt = blocked ? 0.f : extra;
        last  = timer > 0 ? last + dealt : dealt;
        timer = 10;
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

void strongerBlocked() {
    // 2 is blocked, then 5 is blocked in the same window.
    Host host;
    host.hit(2, true);
    host.tick(3);
    CHECK(host.last == 2 && host.timer == 7);
    CHECK(host.hit(5, true) == 0 && host.timer == 10 && host.health == 20);
    host.tick();
    CHECK(host.last == 5);
    CHECK(host.hit(4, false) == 0 && host.hit(5, false) == 0 && host.health == 20);
    CHECK(host.hit(6, false) == 1 && host.last == 6);
    // A weaker or equal one never reaches Dodge and changes nothing.
    Host weaker;
    weaker.hit(5, true);
    weaker.tick(3);
    weaker.hit(3, true);
    weaker.hit(5, true);
    weaker.tick();
    CHECK(weaker.last == 5 && weaker.timer == 6 && weaker.health == 20);
    // A real 3, then a blocked 5. The engine would only remember the 3.
    Host real;
    CHECK(real.hit(3, false) == 3);
    real.tick(4);
    CHECK(real.hit(5, true) == 0 && real.last == 3);
    real.tick();
    CHECK(real.last == 5 && real.hit(3, false) == 0 && real.hit(5, false) == 0 && real.health == 17);
    // Three rising hits, one a tick.
    Host rising;
    for (float const amount : {2.f, 4.f, 7.f}) {
        rising.hit(amount, true);
        rising.tick();
        CHECK(rising.last == amount && rising.timer == 9 && rising.health == 20);
    }
    // After the window an old strength no longer counts.
    rising.tick(9);
    CHECK(rising.timer == 0);
    rising.hit(1, true);
    rising.tick();
    CHECK(rising.last == 1);
}

void loggedHits() {
    // The values from the in-game log: 1.84 blocked, then 4.88 three ticks later.
    DodgeStrength strength;
    strength.block(self, 1.84f, 4.88f, 0); // An old strength without a timer.
    auto const first = strength.restore(at(101), true, 0, 9);
    CHECK(first && *first == 1.84f);
    strength.block(at(103), 3.04f, 1.84f, 7);
    auto const second = strength.restore(at(104), true, 1.84f, 9);
    CHECK(second && *second > 4.879f && *second < 4.881f);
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
    // Another mod cancelled the blocked hit, so the earlier timer runs on.
    strength.block(self, 2, 3, 6);
    CHECK(!strength.restore(at(101), true, 3, 5));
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

void deadlyHits() {
    auto const pass = DodgeStrength::survivable;
    // Small hits, weaker repeats and real deaths go through untouched.
    CHECK(pass(9, 0, 0, 20) == 9 && pass(0, 0, 0, 20) == 0 && pass(40, 0, 0, 0) == 40);
    CHECK(pass(40, 40, 6, 20) == 40 && pass(30, 40, 6, 20) == 30);
    for (float const health : {1.f, 2.f, 20.f, 40.f})
        for (float const last : {0.f, 5.f, 60.f})
            for (int const timer : {0, 6}) {
                float const before = timer ? last : 0.f;
                float const passed = pass(before + 100, last, timer, health);
                // Still a new hit for the engine, and never deadly at any difficulty.
                CHECK(passed > before && (passed - before) * 1.5f < health);
            }
    CHECK(pass(40, 9, 0, 20) == 5); // An old strength without a timer does not count.
    // The remembered strength matches the full hit after armour. 40 becomes 30,
    // so the engine offers 3.75 of the 5 passed.
    auto const full = DodgeStrength::original;
    CHECK(full(3, 9, 0, 1) == 3 && full(3, 2, 6, 1) == 3);
    CHECK(full(3.75f, 9, 0, 40 / 5.f) == 30);
    float const passed = pass(40, 2, 6, 20), offered = passed * .75f - 2;
    CHECK(offered > 0 && std::abs(full(offered, 2, 6, 40 / passed) - 28) < .001f);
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
    strongerBlocked();
    bypass();
    existingDamage();
    sameTick();
    loggedHits();
    otherTargets();
    deadlyHits();
    badInput();
    std::puts("Dodge strength tests passed");
}
