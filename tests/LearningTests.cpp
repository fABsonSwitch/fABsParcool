// Standalone C++20 host simulation. No game SDK or live player data.
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

class Player {
public:
    static int LEVEL() { return 1; }
};

class ServerPlayer : public Player {
public:
    struct Attribute {
        float mCurrentValue;
    };
    struct AttributeRef {
        Attribute* mPtr;
    };
    struct RuntimeID {
        std::uint64_t rawID;
    };

    Attribute             xp{3};
    RuntimeID             id{1};
    std::set<std::string> tags{"other_mod"};
    int                   world  = 0;
    int                   debits = 0;
    bool                  client = false, alive = true, missing = false;
    bool                  full = false, rejectDebit = false, partialDebit = false, throwAfterDebit = false;

    bool         isClientSide() const { return client; }
    bool         isAlive() const { return alive; }
    int&         getLevel() { return world; }
    RuntimeID    getRuntimeID() const { return id; }
    AttributeRef getAttribute(int) { return {missing ? nullptr : &xp}; }
    bool         hasTag(std::string const& tag) const { return tags.contains(tag); }
    bool         addTag(std::string const& tag) { return !full && tags.insert(tag).second; }
    bool         removeTag(std::string const& tag) { return tags.erase(tag) != 0; }
    void         addLevels(int change) {
        if (change < 0) {
            ++debits;
            if (rejectDebit) return;
            if (partialDebit) change = -1;
        }
        xp.mCurrentValue += static_cast<float>(change);
        if (change < 0 && throwAfterDebit) throw std::runtime_error("simulated failed debit");
    }
};

#define PARCOOL_LEARNING_TEST
#include "../src/Learning.cpp"

namespace parcool::settings {
Config config;
Config current() noexcept { return config; }
} // namespace parcool::settings

namespace {
using namespace parcool::learning;

void check(bool condition, int line) {
    if (condition) return;
    std::fprintf(stderr, "Learning check failed at line %d\n", line);
    std::exit(EXIT_FAILURE);
}
#define CHECK(condition) check((condition), __LINE__)

void testPlayerData() {
    ServerPlayer host;
    CHECK(start({}));
    CHECK(!progress().ready && !request(false));
    tick(host);
    auto p = progress();
    CHECK(p.ready && !p.runLearned && !p.swimLearned && p.level == 3);
    CHECK(p.runCost == 1 && p.swimCost == 2);
    CHECK(!request(true));
    CHECK(request(false) && !request(false));
    CHECK(host.tags.size() == 1 && host.debits == 0 && progress().pending);
    tick(host);
    p = progress();
    CHECK(!p.pending && p.runLearned && !p.swimLearned && p.level == 2);
    CHECK(!request(false) && request(true));
    tick(host);
    p = progress();
    CHECK(p.runLearned && p.swimLearned && p.level == 0);
    CHECK(host.debits == 2 && host.hasTag("other_mod") && host.tags.size() == 3);
    host.xp.mCurrentValue = 10;
    tick(host);
    CHECK(!request(false) && !request(true));
    reset();
    CHECK(!progress().ready && !request(false));
    ServerPlayer other;
    tick(other);
    CHECK(!progress().runLearned && !progress().swimLearned);
    reset();
    ServerPlayer reloaded;
    reloaded.tags = host.tags;
    tick(reloaded);
    CHECK(progress().runLearned && progress().swimLearned && reloaded.debits == 0);
}

void testRevalidation() {
    ServerPlayer host, other;
    tick(host);
    CHECK(request(false));
    tick(other); // Same runtime ID in a different world.
    CHECK(other.debits == 0 && !progress().pending);
    tick(host);
    CHECK(request(false));
    ++host.id.rawID;
    tick(host);
    CHECK(host.debits == 0 && !progress().pending);
    CHECK(request(false));
    reset();
    tick(host);
    CHECK(host.debits == 0);
    CHECK(request(false));
    host.xp.mCurrentValue = 0;
    tick(host);
    CHECK(host.debits == 0 && !request(false));
    host.xp.mCurrentValue = 3;
    tick(host);
    CHECK(request(false));
    host.tags.insert("fabsparcool.learned.fast_run"); // Already granted elsewhere.
    tick(host);
    CHECK(host.debits == 0 && request(true));
    host.tags.erase("fabsparcool.learned.fast_run"); // Lost the prerequisite.
    tick(host);
    CHECK(host.debits == 0 && !request(true));
    CHECK(request(false));
    host.alive = false;
    tick(host);
    CHECK(!progress().ready && host.debits == 0);
    host.alive  = true;
    host.client = true;
    tick(host);
    CHECK(!progress().ready);
    host.client  = false;
    host.missing = true;
    tick(host);
    CHECK(!progress().ready);
    host.missing = false;
    for (float value : {-1.0f, 1.5f, std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()}) {
        host.xp.mCurrentValue = value;
        tick(host);
        CHECK(!progress().ready && !request(false));
    }
}

void testRollback() {
    ServerPlayer host;
    host.full = true;
    tick(host);
    CHECK(request(false));
    tick(host);
    CHECK(host.debits == 0 && !progress().runLearned);
    host.full        = false;
    host.rejectDebit = true;
    CHECK(request(false));
    tick(host);
    CHECK(!progress().runLearned && host.tags.size() == 1 && progress().level == 3);
    host.rejectDebit     = false;
    host.throwAfterDebit = true;
    CHECK(request(false));
    tick(host);
    CHECK(!progress().runLearned && host.tags.size() == 1 && progress().level == 3);
    host.throwAfterDebit = false;
    CHECK(request(false));
    tick(host);
    host.partialDebit = true;
    CHECK(request(true));
    tick(host);
    CHECK(progress().runLearned && !progress().swimLearned && progress().level == 2);
    CHECK(host.tags.size() == 2 && host.hasTag("other_mod"));
}

void testCrawlAndJump() {
    using parcool::settings::config;
    ServerPlayer host;
    host.xp.mCurrentValue = 4;
    reset();
    tick(host);
    CHECK(!request(Skill::ChargeJump) && !request(static_cast<Skill>(99)));
    CHECK(Progress::cost(Skill::Crawl) == 1 && Progress::cost(Skill::ChargeJump) == 3);
    CHECK(request(Skill::Crawl));
    config.skillTree = false;
    tick(host);
    CHECK(host.debits == 0 && !progress().pending && !request(Skill::Crawl));
    config.skillTree = true;
    CHECK(request(Skill::Crawl));
    config.enabled = false;
    tick(host);
    CHECK(host.debits == 0 && !request(Skill::Crawl));
    config.enabled    = true;
    config.useStamina = false;
    CHECK(request(Skill::Crawl));
    tick(host);
    CHECK(progress().level == 3 && progress().crawlLearned && !progress().runLearned);
    CHECK(!request(Skill::Crawl) && request(Skill::ChargeJump));
    tick(host);
    reset();
    tick(host);
    auto const p = progress();
    CHECK(p.level == 0 && p.learned(Skill::ChargeJump) && p.learned(Skill::Crawl));
    CHECK(!p.learned(Skill::Run) && !p.learned(Skill::Swim) && !request(Skill::ChargeJump));
    CHECK(host.debits == 2);
    config = {};
}

void testRegistry() {
    ServerPlayer host;
    host.xp.mCurrentValue = 69;
    CHECK(start({}));
    tick(host);
    CHECK(skills.size() == 22 && info(Skill::None) == nullptr);
    CHECK(!registerSkill(Skill::None) && !registerSkill(Skill::LongJump));
    CHECK(!progress().available(Skill::TrickJump) && !request(Skill::TrickJump));
    CHECK(registerSkill(Skill::TrickJump) && registerSkill(Skill::LongJump));
    CHECK(progress().available(Skill::LongJump) && !request(Skill::LongJump));
    CHECK(info(Skill::LongJump)->parent == Skill::TrickJump);
    CHECK(info(Skill::TrickJump)->parent == Skill::Run);
    for (auto const& skill : skills) {
        CHECK(info(skill.id) == &skill && registerSkill(skill.id));
        CHECK(!progress().learned(skill.id));
    }
    tick(host);
    CHECK(host.debits == 0 && host.tags.size() == 1 && progress().level == 69);
    for (auto const& skill : skills) {
        auto const p = progress();
        CHECK(p.available(skill.id) && p.canLearn(skill.id));
        CHECK(request(skill.id) && !request(skill.id));
        tick(host);
        CHECK(progress().level == p.level - skill.cost && progress().learned(skill.id));
        CHECK(host.hasTag(std::string("fabsparcool.learned.") + skill.key));
    }
    CHECK(host.debits == 22 && progress().level == 0);
    reset();
    tick(host);
    for (auto const& skill : skills) CHECK(progress().learned(skill.id));
    CHECK(start({}));
    tick(host);
    CHECK(!progress().available(Skill::LongJump) && !progress().learned(Skill::LongJump));
    CHECK(host.debits == 22 && host.tags.size() == 23);
}

void testConcurrentRequests() {
    ServerPlayer host;
    tick(host);
    std::atomic<int>         accepted{};
    std::vector<std::thread> clicks;
    for (int i = 0; i < 8; ++i) {
        clicks.emplace_back([&] {
            for (int attempt = 0; attempt < 100; ++attempt) {
                if (request(false)) ++accepted;
                CHECK(progress().level == 3);
            }
        });
    }
    for (auto& click : clicks) click.join();
    CHECK(accepted == 1 && host.debits == 0);
    tick(host);
    CHECK(host.debits == 1 && progress().level == 2);
}
} // namespace

int main() {
    testPlayerData();
    testRevalidation();
    testRollback();
    testCrawlAndJump();
    testRegistry();
    testConcurrentRequests();
    std::puts("PASS ParCool skill costs, player tags, revalidation, XP rollback and UI queue");
}
