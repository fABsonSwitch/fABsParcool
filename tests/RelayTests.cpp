// Standalone C++20 checks of the client and dedicated server messages.
#include "../src/RelayWire.h"

#include <cstdio>
#include <cstdlib>
#include <limits>
#include <random>

using namespace parcool;
using learning::Skill;

static int checks = 0;
#define CHECK(x) (++checks, (x) ? void() : (std::printf("FAIL line %d %s\n", __LINE__, #x), std::exit(1)))

template <class T>
static bool decode(std::string const& raw, relay::Kind want, T& out) {
    relay::Reader r(raw);
    relay::Kind   kind{};
    return r.get(kind) && kind == want && relay::read(r, out);
}
template <class T>
static void exact(std::string const& raw, relay::Kind kind) {
    T out{};
    CHECK(decode(raw, kind, out));
    for (std::size_t n = 0; n < raw.size(); ++n) CHECK(!decode(raw.substr(0, n), kind, out));
    CHECK(!decode(raw + 'x', kind, out));
}

int main() {
    relay::Action a{7, relay::Control | relay::Moving | relay::Dodging | relay::Swimming, 3, .04f, 12.5f};
    exact<relay::Action>(relay::encode(a), relay::Kind::Act);
    exact<relay::Rules>(relay::encode(relay::Rules{}), relay::Kind::Welcome);
    exact<learning::Progress>(relay::encode(learning::Progress{}), relay::Kind::Progress);
    exact<Skill>(relay::learn(Skill::Dodge), relay::Kind::Learn);
    exact<relay::Use>(relay::encode(relay::Use{3, {1, 64, -9}, false, true}), relay::Kind::Hook);
    Breakfall::Landing fall;
    fall.mode       = Breakfall::Mode(1);
    fall.multiplier = .4f;
    exact<Breakfall::Landing>(relay::encode(fall), relay::Kind::Landing);
    CHECK(relay::encode(a).size() <= 64 && relay::encode(relay::Use{}).size() <= 64);

    { // Bad values never decode.
        relay::Use         u;
        Skill              s{};
        Breakfall::Landing l;
        CHECK(!decode(relay::encode(relay::Use{9, {0, 0, 0}}), relay::Kind::Hook, u));
        CHECK(!decode(relay::encode(relay::Use{-1, {0, 0, 0}}), relay::Kind::Hook, u));
        CHECK(!decode(relay::encode(relay::Use{0, {0, 99999, 0}}), relay::Kind::Hook, u));
        CHECK(!decode(relay::learn(Skill::None), relay::Kind::Learn, s));
        fall.multiplier = std::numeric_limits<float>::infinity();
        CHECK(!decode(relay::encode(fall), relay::Kind::Landing, l));
        auto raw = relay::encode(relay::Rules{});
        raw[1] ^= 1; // another protocol version
        relay::Rules rules;
        CHECK(!decode(raw, relay::Kind::Welcome, rules));
    }

    // Skills decide what a request may do.
    relay::Rules       rules;
    learning::Progress none, all;
    all.ready    = true;
    all.unlocked = all.registered = ~0u;
    all.runLearned = all.swimLearned = all.crawlLearned = all.chargeJumpLearned = true;
    auto packet = [](std::uint32_t flags, float bonus = 0) { return relay::Action{2, flags, 1, bonus, 0}; };
    std::uint32_t const gated = relay::Dodging | relay::CrawlPose | relay::CanBreakfall | relay::RollHeld | relay::TapHeld
                              | relay::Descending | relay::Sky;
    auto ok = relay::accept(packet(relay::Control | gated, .02f), 1, rules, none);
    CHECK(ok && !(ok->flags & gated) && ok->bonus == 0);
    ok = relay::accept(packet(relay::Control | gated, 9.f), 1, rules, all);
    CHECK(ok && (ok->flags & gated) == gated && ok->bonus == relay::runBonus);
    ok = relay::accept(packet(relay::Control | relay::Swimming, 9.f), 1, rules, all);
    CHECK(ok && ok->bonus == relay::swimBonus);
    CHECK(relay::runBonus >= .02f * 1.15f && relay::swimBonus >= .04f * 1.15f);
    rules.allowed = ~learning::bit(Skill::Dodge);
    ok            = relay::accept(packet(relay::Control | gated), 1, rules, all);
    CHECK(ok && !ok->has(relay::Dodging) && ok->has(relay::CrawlPose));
    rules = {};
    rules.skillTree = false;
    CHECK(relay::accept(packet(relay::Control | relay::Dodging), 1, rules, none)->has(relay::Dodging));
    rules.enabled = false;
    ok            = relay::accept(packet(relay::Control | gated | relay::Moving, .02f), 1, rules, all);
    CHECK(ok && !ok->flags && ok->bonus == 0);
    rules = {};
    ok    = relay::accept(packet(gated | relay::Moving, .02f), 1, rules, all); // no Control
    CHECK(ok && !ok->flags && ok->bonus == 0);

    // Old, repeated, unknown or broken requests change nothing.
    CHECK(!relay::accept(packet(relay::Control), 2, rules, all));
    CHECK(!relay::accept(packet(relay::Control), 3, rules, all));
    CHECK(relay::accept(packet(relay::Control), 0xffffffffu, rules, all));
    CHECK(!relay::accept(packet(1u << 20), 1, rules, all));
    for (float bad : {-.01f, std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()}) {
        CHECK(!relay::accept(packet(relay::Control, bad), 1, rules, all));
        auto p = packet(relay::Control);
        p.descentStart = bad;
        CHECK(bool(relay::accept(p, 1, rules, all)) == (bad < 0));
    }

    { // Movement tolerance always runs out.
        relay::Lease lease;
        CHECK(!lease.tick());
        lease.renew(true);
        int held = 0;
        for (int i = 0; i < 100; ++i) { lease.renew(false); held += lease.tick(); }
        CHECK(held == relay::graceTicks);
    }
    { // A flood is cut off, a normal client is not.
        relay::Budget budget;
        int           taken = 0;
        for (int i = 0; i < 1000; ++i) taken += budget.take();
        CHECK(taken == 40);
        for (int i = 0; i < 1000; ++i) { budget.tick(); CHECK(budget.take()); }
    }

    // Cables survive the trip in parts, with their power state.
    for (std::size_t count : {std::size_t(0), std::size_t(1), std::size_t(3000)}) {
        zipline::Connections graph;
        for (std::size_t i = 0; i < count; ++i) {
            int const     x = int(i % 100) * 3, z = int(i / 100) * 30;
            zipline::Hook p{{x, 70, z}}, q{{x, 72, z + 20}};
            auto shape = zipline::Shape::create(p.point(), q.point(), zipline::Tension(1));
            CHECK(shape);
            graph.lines.push_back({p.cell, q.cell, zipline::Tension(1), 0x123456u, *shape, {}, {}});
            graph.lines.back().powered = i % 3 == 0;
        }
        auto const   parts = relay::encode(2, 5, graph);
        relay::Lines lines;
        std::optional<zipline::Connections> got;
        int dimension = -1;
        CHECK(count < 3000 || parts.size() > 1);
        for (auto const& part : parts) {
            CHECK(part.size() < relay::limit);
            CHECK(!got);
            relay::Reader r(part);
            relay::Kind   kind{};
            CHECK(r.get(kind) && kind == relay::Kind::Lines);
            got = lines.add(r, dimension);
        }
        CHECK(got && dimension == 2 && got->lines.size() == count);
        for (std::size_t i = 0; i < count; ++i)
            CHECK(got->lines[i].first == graph.lines[i].first && got->lines[i].second == graph.lines[i].second
                  && got->lines[i].powered == graph.lines[i].powered && got->lines[i].color == graph.lines[i].color);
        if (parts.size() > 1) { // A missing part never yields a partial set.
            relay::Lines broken;
            for (std::size_t i = 0; i < parts.size(); ++i) {
                if (i == 1) continue;
                relay::Reader r(parts[i]);
                relay::Kind   kind{};
                r.get(kind);
                CHECK(!broken.add(r, dimension));
            }
        }
    }

    // Random bytes must be refused or decoded without harm.
    std::mt19937 random(98);
    for (int i = 0; i < 200000; ++i) {
        std::string raw(random() % 64, '\0');
        for (auto& c : raw) c = char(random());
        relay::Reader r(raw);
        relay::Kind   kind{};
        if (!r.get(kind)) continue;
        relay::Action      x;
        relay::Use         u;
        relay::Rules       v;
        relay::Lines       lines;
        Skill              s{};
        Breakfall::Landing l;
        learning::Progress p;
        int                d{};
        if (auto q = r; relay::read(q, x))
            if (auto y = relay::accept(x, 0, {}, all)) CHECK(y->bonus >= 0 && y->bonus <= relay::swimBonus);
        if (auto q = r; relay::read(q, u)) CHECK(u.slot >= 0 && u.slot < 9);
        if (auto q = r; relay::read(q, s)) CHECK(learning::info(s));
        if (auto q = r; relay::read(q, l)) CHECK(std::isfinite(l.multiplier));
        { auto q = r; (void)relay::read(q, v); }
        { auto q = r; (void)relay::read(q, p); }
        (void)lines.add(r, d);
    }
    std::printf("RelayTests passed (%d checks)\n", checks);
}
