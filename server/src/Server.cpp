// fABs' ParCool for a Windows Bedrock Dedicated Server.
// The client runs each move. This side decides which moves a player may use,
// accepts their steps within a limit and owns damage, skills, items and cables.
#include "CrawlPose.h"
#include "Dodge.h"
#include "DodgeStrength.h"
#include "Friction.h"
#include "RelayPacket.h"
#include "Settings.h"
#include "SlideDown.h"
#include "Wall.h"
#include "ZiplineHost.h"

#include "ll/api/event/EventBus.h"
#include "ll/api/event/entity/ActorHurtEvent.h"
#include "ll/api/event/player/PlayerDisconnectEvent.h"
#include "ll/api/memory/Hook.h"
#include "ll/api/mod/NativeMod.h"
#include "ll/api/mod/RegisterHelper.h"
#include "mc/deps/core/math/Color.h"
#include "mc/deps/shared_types/legacy/actor/ActorDamageCause.h"
#include "mc/deps/shared_types/legacy/actor/ArmorSlot.h"
#include "mc/network/NetworkIdentifier.h"
#include "mc/platform/UUID.h"
#include "mc/deps/vanilla_components/StateVectorComponent.h"
#include "mc/entity/components/ServerPlayerMovementComponent.h"
#include "mc/entity/systems/DefaultMoveSystems.h"
#include "mc/world/actor/ActorDamageSource.h"
#include "mc/world/actor/ActorHurtResult.h"
#include "mc/world/actor/HurtParameters.h"
#include "mc/world/attribute/AttributeInstance.h"
#include "mc/world/attribute/AttributeModifier.h"
#include "mc/world/attribute/MutableAttributeWithContext.h"
#include "mc/world/attribute/SharedAttributes.h"

#include <nlohmann/json.hpp>

#include <deque>
#include <fstream>
#include <map>
#include <mutex>
#include <unordered_map>

namespace parcool {
namespace {
relay::Rules rules;
int          perfectTicks{};
} // namespace

// Learning.cpp asks for settings. On a server these come from server.json.
namespace settings {
Config current() noexcept {
    Config c;
    c.enabled            = rules.enabled;
    c.skillTree          = rules.skillTree;
    c.damageWithoutGlove = rules.damageWithoutGlove;
    return c;
}
} // namespace settings

namespace {
using learning::Skill;
using Id   = std::uint64_t;
using Json = nlohmann::ordered_json;

// Hide In Block still needs a local host, so it stays off here.
std::uint32_t const everySkill = [] {
    std::uint32_t all{};
    for (auto const& s : learning::skills)
        if (s.id != Skill::HideInBlock) all |= learning::bit(s.id);
    return all;
}();

auto& log() { return ll::mod::NativeMod::current()->getLogger(); }

void configure(std::filesystem::path const& dir) {
    rules = {};
    Json doc{{"enabled", true}, {"skillTree", true}, {"damageWithoutGlove", true}, {"actions", Json::object()}};
    for (auto const& s : learning::skills)
        if (everySkill & learning::bit(s.id)) doc["actions"][s.key] = true;
    auto const file = dir / "server.json";
    if (std::ifstream in(file); in) {
        auto const saved = Json::parse(in, nullptr, false);
        if (!saved.is_object()) throw std::runtime_error("config/server.json is not valid JSON");
        auto take = [](Json& to, Json const& from, std::string const& key) {
            if (!from.contains(key)) return;
            if (!from.at(key).is_boolean()) throw std::runtime_error("config/server.json needs true or false for " + key);
            to[key] = from.at(key);
        };
        for (auto const* k : {"enabled", "skillTree", "damageWithoutGlove"}) take(doc, saved, k);
        if (saved.contains("actions") && saved["actions"].is_object())
            for (auto const& s : learning::skills)
                if (everySkill & learning::bit(s.id)) take(doc["actions"], saved["actions"], s.key);
    } else {
        std::filesystem::create_directories(dir);
        std::ofstream(file) << doc.dump(2) << '\n';
    }
    rules.enabled            = doc["enabled"].get<bool>();
    rules.skillTree          = doc["skillTree"].get<bool>();
    rules.damageWithoutGlove = doc["damageWithoutGlove"].get<bool>();
    rules.allowed            = 0;
    for (auto const& s : learning::skills)
        if ((everySkill & learning::bit(s.id)) && doc["actions"][s.key].get<bool>()) rules.allowed |= learning::bit(s.id);
}

struct Guest {
    Id                       id{};
    std::uintptr_t           address{};
    int                      dimension{};
    bool                     greeted{};
    relay::Action            action;
    bool                     heard{};
    std::uint32_t            epoch{};
    int                      silent{};
    relay::Budget            budget;
    relay::Lease             lease;
    bool                     leased{};
    learning::Progress       progress;
    int                      progressAge{};
    bool                     progressSent{};
    std::optional<std::pair<int, unsigned>> cables;
    int                      dodgeTicks{Dodge::protectedTicks + 1};
    bool                     dodgeHeld{};
    DodgeStrength            strength;
    Breakfall                breakfall;
    crawl::Pose              pose;
    ::AABBShapeComponent const* prone{};
    SlideDown::Host          descent;
    bool                     descending{};
    bool                     modified{};
};
struct Letter {
    NetworkIdentifier from;
    std::string       body;
};
std::mutex                                                       mail;
std::deque<Letter>                                               inbox;
std::unordered_map<NetworkIdentifier, Guest>                     guests;
std::map<int, zipline::HostWorld>                                cables;
std::map<int, int>                                               cableTick;
bool                                                             active{};
// Players lying down, found again by their shape during a travel step.
std::mutex                                                       floor;
std::unordered_map<::AABBShapeComponent const*, crawl::Target>   prone;

void lie(Player& p, Guest& g, bool on) {
    auto const* shape = on ? &*p.mBuiltInComponents->mAABBShapeComponent : nullptr;
    if (shape == g.prone) return;
    std::lock_guard lock(floor);
    if (g.prone) prone.erase(g.prone);
    if (shape) prone.insert_or_assign(shape, crawl::Target{p.getEntityContext().getWeakRef(), g.id, g.dimension});
    g.prone = shape;
}

struct Receive final : ll::network::PacketHandlerBase<Receive, relay::ToServer> {
    void handlePacket(NetworkIdentifier const& from, NetEventCallback&, ll::network::PacketSide,
                      relay::ToServer const& p) const {
        // Nothing a client sends is longer than a few dozen bytes.
        if (p.body.empty() || p.body.size() > 64) return;
        std::lock_guard lock(mail);
        if (inbox.size() < 4096) inbox.push_back({from, p.body});
    }
};

void post(Player const& p, std::string body) {
    relay::ToClient m;
    m.body = std::move(body);
    m.sendTo(p);
}

bool gloves(Player& p) {
    auto is = [](ItemStack const& i) { return !i.isNull() && i.getTypeName() == "parcool:traceur_gloves"; };
    return is(p.getArmor(SharedTypes::Legacy::ArmorSlot::Torso)) || is(p.getSelectedItem()) || is(p.getOffhandSlot());
}
bool boots(Player& p) {
    auto const& i = p.getArmor(SharedTypes::Legacy::ArmorSlot::Feet);
    return !i.isNull() && i.getTypeName() == "parcool:traceur_boots";
}

// The same modifiers the client applies, so both sides agree on the speed.
bool speed(Player& player, float bonus, bool worn) {
    static auto const key     = ::mce::UUID::fromString("ab7cd50a-4289-4639-8352-7af12a7aa67c");
    static auto const bootKey = ::mce::UUID::fromString("6826905b-06ad-44a2-be83-b4c37bf1851c");
    auto  ref       = player.getMutableAttribute(::SharedAttributes::MOVEMENT_SPEED());
    auto* attribute = ref.mInstance->mPtr;
    if (!attribute) return false;
    auto apply = [&](auto const& id, char const* name, float amount, ::AttributeModifierOperation op) {
        auto const& modifiers = *attribute->mModifierList;
        auto        it = std::find_if(modifiers.begin(), modifiers.end(), [&](auto const& m) { return *m.mId == id; });
        if (it != modifiers.end()) {
            if (it->mAmount == amount && amount > 0) return;
            attribute->removeModifier(id, *ref.mContext);
        }
        if (amount > 0)
            attribute->addModifier(
                std::make_shared<::AttributeModifier>(id, name, amount, op, ::AttributeOperands::OperandCurrent, false),
                *ref.mContext);
    };
    apply(key, bonus > .03f ? "parcool.modi.fast_swim" : "parcool.modi.fast_run", bonus,
          ::AttributeModifierOperation::OperationAddition);
    apply(bootKey, "parcool.modi.traceur_boots", worn ? .05f : 0.f, ::AttributeModifierOperation::OperationMultiplyBase);
    return bonus > 0 || worn;
}

// Bedrock compares each step with its own simulation and clears this tolerance
// after every step. Renew it each tick while a move runs, then leave it alone.
void tolerate(Player& p, Guest& g, bool on) {
    if (!on && !g.leased) return;
    auto movement = p.getEntityContext().tryGetComponent<::ServerPlayerMovementComponent>();
    if (!movement) return;
    constexpr float wide  = relay::stepLimit * relay::stepLimit;
    auto&           limit = *movement->mAcceptClientPosIfWithinDistanceSq;
    if (on) {
        if (!limit || *limit < wide) limit = wide;
    } else if (limit == wide) limit.reset();
    g.leased = on;
}

void message(ServerPlayer& p, Guest& g, std::string const& raw) {
    relay::Reader r(raw);
    relay::Kind   kind{};
    if (!r.get(kind) || !g.budget.take()) return;
    if (kind == relay::Kind::Hello) {
        std::uint32_t version{};
        if (!r.get(version) || !r.done() || version != relay::protocol) return;
        // A new greeting starts the client's numbering again.
        g.greeted = true;
        g.heard   = false;
        g.action  = {};
        post(p, relay::encode(rules));
        return;
    }
    if (!g.greeted) return;
    switch (kind) {
    case relay::Kind::Act: {
        relay::Action a;
        if (!relay::read(r, a)) return;
        auto const ok = relay::accept(a, g.action.sequence, rules, g.progress);
        if (!ok) return;
        if (!g.heard || g.epoch != ok->epoch) {
            g.epoch        = ok->epoch;
            g.progressSent = false;
            g.cables.reset();
        }
        g.heard  = true;
        g.silent = 0;
        g.action = *ok;
        break;
    }
    case relay::Kind::Learn: {
        Skill s{};
        if (!relay::read(r, s) || !rules.skillTree || !(rules.allowed & learning::bit(s))) return;
        auto const now = learning::read(p, everySkill);
        if (now.canLearn(s)) learning::purchase(p, s, now.level);
        g.progressSent = false; // Answer a refusal too, so the menu unlocks.
        break;
    }
    case relay::Kind::Hook: {
        relay::Use u;
        if (!relay::read(r, u) || !g.action.has(relay::Control)) return;
        auto& world = cables[g.dimension];
        world.tick(p, zipline::Click{g.id, g.dimension, u.slot, u.cell, u.shear, u.secondary});
        if (world.sound) {
            post(p, relay::Writer(relay::Kind::Sound).put(std::uint8_t(world.sound == std::string_view("parcool.zipline.set"))).bytes);
            world.sound = nullptr;
        }
        break;
    }
    default:
        break;
    }
}

bool same(learning::Progress const& a, learning::Progress const& b) {
    return a.ready == b.ready && a.level == b.level && a.unlocked == b.unlocked && a.registered == b.registered;
}

void guestTick(ServerPlayer& p) {
    if (!active || !p.hasRuntimeID()) return;
    auto const& from = p.getNetworkIdentifier();
    std::deque<std::string> work;
    {
        std::lock_guard lock(mail);
        for (auto it = inbox.begin(); it != inbox.end();)
            if (it->from == from) { work.push_back(std::move(it->body)); it = inbox.erase(it); }
            else ++it;
    }
    auto found = guests.find(from);
    if (found == guests.end()) {
        if (work.empty()) return;
        found = guests.try_emplace(from).first;
    }
    auto&      g         = found->second;
    Id const   id        = p.getRuntimeID().rawID;
    auto const address   = reinterpret_cast<std::uintptr_t>(static_cast<::Actor*>(&p));
    int const  dimension = int(p.getDimensionId());
    if (g.id != id || g.address != address || g.dimension != dimension) {
        // Keep the connection, drop everything tied to the old body or place.
        Guest fresh;
        fresh.greeted         = g.greeted;
        fresh.action.sequence = g.action.sequence;
        fresh.heard           = g.heard;
        fresh.epoch           = g.epoch;
        fresh.budget          = g.budget;
        lie(p, g, false);
        if (g.address == address) { tolerate(p, g, false); fresh.modified = g.modified; fresh.pose = g.pose; }
        g           = std::move(fresh);
        g.id        = id;
        g.address   = address;
        g.dimension = dimension;
    }
    g.budget.tick();
    if (!g.progressSent || ++g.progressAge >= 10) {
        g.progressAge  = 0;
        auto const now = learning::read(p, everySkill);
        if (g.heard && (!g.progressSent || !same(now, g.progress))) {
            post(p, relay::encode(now));
            g.progressSent = true;
        }
        g.progress = now;
    }
    for (auto const& raw : work) message(p, g, raw);
    if (!g.greeted) return;
    // A client that stops talking loses its moves, not its connection.
    if (++g.silent > 40) { g.action.flags = 0; g.action.bonus = 0; }
    auto const& a       = g.action;
    bool const  control = p.isAlive() && !p.isSpectator() && !p.getVehicle() && a.has(relay::Control);

    auto& world = cables[dimension];
    if (auto& last = cableTick[dimension]; last != int(p.getLevel().getCurrentServerTick().tickID)) {
        last = int(p.getLevel().getCurrentServerTick().tickID);
        world.tick(p, std::nullopt);
    }
    if (g.heard && !world.storageKey.empty() && !world.locked && g.cables != std::pair{int(a.epoch), world.revision}) {
        g.cables = std::pair{int(a.epoch), world.revision};
        for (auto& part : relay::encode(dimension, world.revision, world.graph)) post(p, std::move(part));
    }

    g.lease.renew(control && a.has(relay::Moving));
    tolerate(p, g, g.lease.tick() && p.isAlive());
    if (control && a.has(relay::CloseGlider) && p.isGliding()) p.stopGliding();

    bool const worn = boots(p) && rules.enabled;
    if (g.modified || worn || (control && a.bonus > 0)) g.modified = speed(p, control ? a.bonus : 0, worn);

    // The window starts at the key press and never lasts longer than Java's.
    bool const dodging = control && a.has(relay::Dodging);
    if (dodging && !g.dodgeHeld) g.dodgeTicks = 0;
    else if (g.dodgeTicks <= Dodge::protectedTicks) ++g.dodgeTicks;
    g.dodgeHeld = dodging;
    if (auto const value = g.strength.restore({id, address, dimension, int(p.mTickCount)}, p.isAlive() && !p.isSpectator(),
                                              float(p.mLastHurt), int(p.mInvulnerableTime)))
        p.mLastHurt = *value;

    g.breakfall.sample(control && (a.has(relay::RollHeld) || a.has(relay::TapHeld)), a.has(relay::RollHeld));
    g.breakfall.serverTick();

    bool const crawl = control && a.has(relay::CrawlPose) && !p.isFlying() && !p.isGliding() && !p.isSleeping()
                    && !p.isSwimming() && !p.isInWater();
    crawl::apply(p, crawl, g.pose);
    lie(p, g, crawl && g.pose.pending());

    // A grip, cable or wall jump ends a fall. Only trust it beside something
    // to hold, or while the rope or cable carries the player.
    bool const held = a.has(relay::Zipline) || a.has(relay::Rope);
    // The cable or rope carries the weight. Without this the server's own copy
    // gathers falling speed and drops the player on any tick without input.
    if (control && held && g.leased)
        if (auto& y = p.mBuiltInComponents->mStateVectorComponent->mPosDelta->y; y < 0.f) y = 0.f;
    if (control && a.has(relay::ClearFall)) {
        bool touching = held;
        if (!touching) try {
            auto const near = Wall::sample(p, false, true);
            touching        = bool(near.direction) || p.getDimensionBlockSource().hasBlock(BlockPos(p.getEyePos())) ;
        } catch (...) {}
        if (touching) p.setFallDistance(0.f);
    }
    if (control && a.has(relay::Sky) && !p.isOnGround()) p.setFallDistance(std::min(float(p.getFallDistance()), 64.f));

    float hurt{};
    if (control && a.has(relay::Descending) && !p.isOnGround() && !p.isFlying() && !p.isGliding() && !p.isInWater()) {
        Wall::Frame wall{};
        try { wall = Wall::sample(p, false, false); } catch (...) {}
        if (wall.loaded && wall.direction) {
            if (!g.descending) {
                auto const& box = p.getAABB();
                g.descent.start(a.descentStart, box.max.y - box.min.y);
                g.descending = true;
            }
            bool const safe     = gloves(p);
            float      distance = p.getFallDistance();
            hurt = g.descent.tick(distance, wall.friction, safe, rules.damageWithoutGlove, SlideDown::deceleration + (safe ? .1 : 0.));
            p.setFallDistance(distance);
        }
    } else { g.descent.reset(); g.descending = false; }
    if (control && a.has(relay::Zipline) && poweredFrictionTick(rules.damageWithoutGlove, a.has(relay::Powered), p.mTickCount)
        && !gloves(p))
        hurt = .3f;
    if (hurt > 0 && !p.isCreative() && p.isAlive()) {
        ::ActorDamageSource source{SharedTypes::Legacy::ActorDamageCause::Contact, {}};
        ::HurtParameters    how{};
        how.mKnockback = how.mIgnition = false;
        how.mExtraKnockbackPower       = 0.f;
        auto&      level   = p.getLevel();
        auto const actor   = p.getRuntimeID();
        auto       resolve = [&] { return level.getRuntimeEntity(actor, false); };
        if (resolve() == &p) applyFriction(static_cast<::Actor&>(p), resolve, [&] { p.hurt(source, hurt, how); });
    }
}

Guest* guest(::Actor& actor) {
    auto const address = reinterpret_cast<std::uintptr_t>(&actor);
    for (auto& [key, g] : guests)
        if (g.address == address && actor.hasRuntimeID() && g.id == actor.getRuntimeID().rawID) return &g;
    return nullptr;
}

// How much stronger a deadly hit was than the one the engine is working on.
float deadly = 1.f;

// The guest whose Dodge protects this actor from the source, if there is one.
Guest* dodger(::Actor& actor, ::ActorDamageSource const& source) {
    if (!active) return nullptr;
    auto* g = guest(actor);
    if (!g || !g->dodgeHeld || g->dodgeTicks > Dodge::protectedTicks || !source.isReducedByArmorReduction()
        || !actor.isAlive())
        return nullptr;
    return g;
}

void hurtEvent(ll::event::ActorHurtEvent& e) {
    if (e.isCancelled() || !(e.damage() > 0.f)) return;
    auto& actor = e.self();
    auto* g     = dodger(actor, e.source());
    if (!g) return;
    float const amount = DodgeStrength::original(e.damage(), float(actor.mLastHurt), int(actor.mInvulnerableTime),
                                                 std::exchange(deadly, 1.f));
    e.damage()         = 0.f;
    g->strength.block({g->id, g->address, g->dimension, int(actor.mTickCount)}, amount, float(actor.mLastHurt),
                      int(actor.mInvulnerableTime));
}

float landing(Player& p, float distance, float multiplier) {
    auto* g = guest(p);
    if (!g || !g->action.has(relay::CanBreakfall) || !p.isAlive() || p.isSpectator() || p.isFlying() || p.isGliding()
        || p.isSleeping() || p.isCrawling() || p.isSwimming() || p.getVehicle() || p.isInWater())
        return multiplier;
    auto const result = g->breakfall.land(true, distance, multiplier, perfectTicks, Breakfall::reductionFor(boots(p)));
    if (result.mode == Breakfall::Mode::None) return multiplier;
    post(p, relay::encode(result));
    return result.cancelled ? 0.f : result.multiplier;
}

LL_TYPE_INSTANCE_HOOK(
    DeadlyHit, ll::memory::HookPriority::Normal, ::Player, &::Player::$_hurt, ::ActorHurtResult,
    ::ActorDamageSource const& source, float damage, ::HurtParameters const& how
) {
    float ratio = 1.f;
    if (damage > 0.f && dodger(*this, source)) {
        float const last   = mLastHurt;
        int const   timer  = mInvulnerableTime;
        float const passed = DodgeStrength::survivable(damage, last, timer, (std::max)(1.f, static_cast<float>(getHealth())));
        if (passed != damage) {
            ratio = damage / passed;
            damage = passed;
        }
    }
    auto const outer  = std::exchange(deadly, ratio);
    auto       result = origin(source, damage, how);
    deadly            = outer;
    return result;
}
LL_TYPE_INSTANCE_HOOK(PlayerTick, ll::memory::HookPriority::Normal, ServerPlayer, &ServerPlayer::$normalTick, void) {
    origin();
    try { parcool::guestTick(*this); } catch (std::exception const& e) { log().error("ParCool player tick failed. {}", e.what()); }
}
LL_STATIC_HOOK(
    Travel, ll::memory::HookPriority::Normal, &::DefaultMoveSystems::doDefaultMoveSystems, void,
    ::StrictEntityContext const& context,
    ::Optional<::OnGroundFlagComponent const> ground,
    ::Optional<::CanStandOnPowderSnowComponent const> snow,
    ::Optional<::CanStandOnPowderSnowFromEquipmentComponent const> equipment,
    ::Optional<::MoveInputComponent const> input,
    ::AABBShapeComponent const& shape,
    ::ActorRotationComponent const& rotation,
    ::ActorDataFlagComponent const& flags,
    ::FallDistanceComponent& fall,
    ::MobTravelComponent& travel,
    ::StateVectorComponent& motion,
    ::IConstBlockSource const& region
) {
    if (active) try {
        std::optional<crawl::Target> target;
        {
            std::lock_guard lock(floor);
            if (auto it = prone.find(&shape); it != prone.end()) target = it->second;
        }
        if (target) crawl::lower(*target, shape);
    } catch (...) {}
    origin(context, ground, snow, equipment, input, shape, rotation, flags, fall, travel, motion, region);
}
LL_TYPE_INSTANCE_HOOK(Fall, ll::memory::HookPriority::Normal, Player, &Player::$causeFallDamageToActor, float,
                      float distance, float multiplier, ::ActorDamageSource source) {
    if (active && source.mCause == ::SharedTypes::Legacy::ActorDamageCause::Fall && distance > 0 && multiplier > 0)
        try { multiplier = landing(*this, distance, multiplier); } catch (...) {}
    return origin(distance, multiplier, source);
}
} // namespace

class Server {
    bool                  ticking{}, falling{}, travelling{}, guarding{};
    ll::event::ListenerPtr damage, leave;

public:
    static Server& instance() { static Server s; return s; }
    bool load() { return true; }
    bool enable() {
        auto& mod = *ll::mod::NativeMod::current();
        try {
            configure(mod.getConfigDir());
            if (!(ticking = PlayerTick::hook() >= 0) || !(falling = Fall::hook() >= 0)
                || !(travelling = Travel::hook() >= 0) || !(guarding = DeadlyHit::hook() >= 0))
                throw std::runtime_error("Cannot attach movement hooks");
            auto& bus = ll::event::EventBus::getInstance();
            damage    = bus.emplaceListener<ll::event::ActorHurtEvent>(hurtEvent, ll::event::EventPriority::Low);
            leave     = bus.emplaceListener<ll::event::PlayerDisconnectEvent>([](ll::event::PlayerDisconnectEvent& e) {
                auto it = guests.find(e.self().getNetworkIdentifier());
                if (it == guests.end()) return;
                lie(e.self(), it->second, false);
                guests.erase(it);
            });
            if (!damage || !leave) throw std::runtime_error("Cannot register events");
            active = true;
            log().info("fABsParcool " PARCOOL_BUILD " | Dedicated server enabled");
            return true;
        } catch (std::exception const& e) { log().error("ParCool startup failed. {}", e.what()); }
        disable();
        return false;
    }
    bool disable() {
        active    = false;
        auto& bus = ll::event::EventBus::getInstance();
        if (damage && bus.removeListener(damage)) damage.reset();
        if (leave && bus.removeListener(leave)) leave.reset();
        if (ticking && PlayerTick::unhook()) ticking = false;
        if (falling && Fall::unhook()) falling = false;
        if (travelling && Travel::unhook()) travelling = false;
        if (guarding && DeadlyHit::unhook()) guarding = false;
        {
            std::lock_guard lock(floor);
            prone.clear();
        }
        guests.clear();
        cables.clear();
        cableTick.clear();
        return !damage && !leave && !ticking && !falling && !travelling && !guarding;
    }
};
} // namespace parcool
LL_REGISTER_MOD(parcool::Server, parcool::Server::instance());
