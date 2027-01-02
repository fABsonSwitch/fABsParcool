#pragma once

#include "Breakfall.h"
#include "RelayState.h"
#include "ZiplineStorage.h"

#include <bit>
#include <cstring>
#include <string>
#include <string_view>
#include <type_traits>

// Bounded messages between ParCool on a client and on a dedicated server.
namespace parcool::relay {
enum class Kind : std::uint8_t { Hello = 1, Act, Learn, Hook, Welcome = 64, Progress, Landing, Lines, Sound };

inline constexpr std::size_t limit = 32 * 1024;

class Writer {
public:
    explicit Writer(Kind kind) { put(kind); }
    template <class T>
        requires std::is_trivially_copyable_v<T>
    Writer& put(T const& v) {
        char raw[sizeof(T)];
        std::memcpy(raw, &v, sizeof(T));
        bytes.append(raw, sizeof(T));
        return *this;
    }
    Writer& text(std::string_view v) { bytes.append(v); return *this; }
    std::string bytes;
};

class Reader {
public:
    explicit Reader(std::string_view v) : left(v) {}
    template <class T>
        requires(std::is_arithmetic_v<T> || std::is_enum_v<T>) && (!std::is_same_v<T, bool>)
    bool get(T& v) {
        if (left.size() < sizeof(T)) return false;
        std::memcpy(&v, left.data(), sizeof(T));
        left.remove_prefix(sizeof(T));
        return true;
    }
    bool get(bool& v) {
        std::uint8_t b{};
        if (!get(b) || b > 1) return false;
        v = b != 0;
        return true;
    }
    bool             done() const { return left.empty(); }
    std::string_view rest() const { return left; }

private:
    std::string_view left;
};

struct Use {
    int           slot{};
    zipline::Cell cell{};
    bool          shear{}, secondary{};
};

inline std::string encode(Action const& a) {
    return Writer(Kind::Act).put(a.sequence).put(a.flags).put(a.epoch).put(a.bonus).put(a.descentStart).bytes;
}
inline bool read(Reader& r, Action& a) {
    return r.get(a.sequence) && r.get(a.flags) && r.get(a.epoch) && r.get(a.bonus) && r.get(a.descentStart) && r.done();
}
inline std::string hello() { return Writer(Kind::Hello).put(protocol).bytes; }
inline std::string learn(learning::Skill s) { return Writer(Kind::Learn).put(std::uint8_t(s)).bytes; }
inline bool read(Reader& r, learning::Skill& s) {
    std::uint8_t v{};
    if (!r.get(v) || !r.done() || v >= learning::skills.size()) return false;
    s = learning::Skill(v);
    return true;
}
inline std::string encode(Use const& u) {
    return Writer(Kind::Hook).put(u.slot).put(u.cell[0]).put(u.cell[1]).put(u.cell[2]).put(u.shear).put(u.secondary).bytes;
}
inline bool read(Reader& r, Use& u) {
    return r.get(u.slot) && r.get(u.cell[0]) && r.get(u.cell[1]) && r.get(u.cell[2]) && r.get(u.shear)
        && r.get(u.secondary) && r.done() && u.slot >= 0 && u.slot < 9 && zipline::validCell(u.cell);
}
inline std::string encode(Rules const& v) {
    return Writer(Kind::Welcome).put(protocol).put(v.enabled).put(v.skillTree).put(v.allowed).put(v.damageWithoutGlove).bytes;
}
inline bool read(Reader& r, Rules& v) {
    std::uint32_t version{};
    return r.get(version) && version == protocol && r.get(v.enabled) && r.get(v.skillTree) && r.get(v.allowed)
        && r.get(v.damageWithoutGlove) && r.done();
}
inline std::string encode(learning::Progress const& p) {
    return Writer(Kind::Progress).put(p.ready).put(p.level).put(p.registered).put(p.unlocked).bytes;
}
inline bool read(Reader& r, learning::Progress& p) {
    using learning::Skill;
    p = {};
    if (!(r.get(p.ready) && r.get(p.level) && r.get(p.registered) && r.get(p.unlocked) && r.done())) return false;
    p.runLearned        = (p.unlocked & bit(Skill::Run)) != 0;
    p.swimLearned       = (p.unlocked & bit(Skill::Swim)) != 0;
    p.crawlLearned      = (p.unlocked & bit(Skill::Crawl)) != 0;
    p.chargeJumpLearned = (p.unlocked & bit(Skill::ChargeJump)) != 0;
    return true;
}
inline std::string encode(Breakfall::Landing const& l) {
    return Writer(Kind::Landing).put(std::uint8_t(l.mode)).put(l.perfect).put(l.cancelled).put(l.multiplier).put(l.distance).bytes;
}
inline bool read(Reader& r, Breakfall::Landing& l) {
    std::uint8_t mode{};
    if (!(r.get(mode) && r.get(l.perfect) && r.get(l.cancelled) && r.get(l.multiplier) && r.get(l.distance) && r.done())
        || mode < 1 || mode > 2 || !std::isfinite(l.multiplier) || !std::isfinite(l.distance))
        return false;
    l.mode = Breakfall::Mode(mode);
    return true;
}

// Cables travel in parts. A new revision replaces an unfinished older one.
inline std::vector<std::string> encode(int dimension, std::uint32_t revision, zipline::Connections const& graph) {
    std::string data = zipline::serialize(graph);
    for (auto const& line : graph.lines) data += line.powered ? '1' : '0';
    constexpr std::size_t    part  = 24 * 1024;
    std::uint32_t const      count = std::uint32_t(data.size() / part + 1);
    std::vector<std::string> out;
    for (std::uint32_t i = 0; i < count; ++i)
        out.push_back(Writer(Kind::Lines).put(dimension).put(revision).put(i).put(count)
                          .text(std::string_view(data).substr(i * part, part)).bytes);
    return out;
}
class Lines {
public:
    std::optional<zipline::Connections> add(Reader r, int& dimension) {
        int           where{};
        std::uint32_t rev{}, i{}, n{};
        if (!(r.get(where) && r.get(rev) && r.get(i) && r.get(n)) || n == 0 || n > 96 || i >= n) return {};
        if (i == 0) { data.clear(); next = 0; revision = rev; count = n; place = where; }
        if (rev != revision || n != count || where != place || i != next) { next = ~0u; return {}; }
        data.append(r.rest());
        if (++next != count) return {};
        next            = ~0u;
        auto const body = data.rfind('\n');
        if (body == std::string::npos) return {};
        auto const signal = data.substr(body + 1);
        auto       graph  = zipline::deserialize(data.substr(0, body + 1));
        if (!graph || signal.size() != graph->lines.size()) return {};
        for (std::size_t k = 0; k < signal.size(); ++k) graph->lines[k].powered = signal[k] == '1';
        dimension = place;
        return graph;
    }

private:
    std::string   data;
    std::uint32_t revision{}, next{~0u}, count{};
    int           place{};
};
} // namespace parcool::relay
