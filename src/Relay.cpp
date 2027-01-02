#include "Relay.h"
#include "FallAdapter.h"
#include "RelayPacket.h"
#include "ZiplineAdapter.h"

#include "ll/api/service/Bedrock.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/legacy/ActorRuntimeID.h"
#include "mc/server/ServerInstance.h"

#include <deque>
#include <mutex>

namespace parcool::relay {
namespace {
std::mutex              guard;
std::deque<std::string> inbox;
struct Link {
    bool                 greeted{};
    int                  wait{};
    std::optional<Rules> rules;
    Lines                lines;
    Action               last;
    std::uint32_t        sequence{};
    int                  quiet{};
    std::uint32_t        epoch{1};
} link;

// Only queue here. Everything else happens on the client tick.
struct Receive final : ll::network::PacketHandlerBase<Receive, ToClient> {
    void handlePacket(NetworkIdentifier const&, NetEventCallback&, ll::network::PacketSide, ToClient const& p) const {
        std::lock_guard lock(guard);
        if (inbox.size() < 256) inbox.push_back(p.body);
    }
};
void post(std::string body) {
    ToServer p;
    p.body = std::move(body);
    p.sendToServer();
}
} // namespace

void reset() noexcept {
    std::lock_guard lock(guard);
    inbox.clear();
    link = {};
}

void renew() noexcept { ++link.epoch; }

std::optional<Rules> poll(LocalPlayer& player, std::uint64_t id) {
    if (ll::service::getServerInstance() || !ToServer::canSendToServer()) {
        if (link.greeted) reset();
        return {};
    }
    if (!link.rules && --link.wait <= 0) {
        link.greeted = true;
        link.wait    = 100;
        post(hello());
    }
    std::deque<std::string> work;
    {
        std::lock_guard lock(guard);
        work.swap(inbox);
    }
    for (auto const& raw : work) {
        Reader r(raw);
        Kind   kind{};
        if (!r.get(kind)) continue;
        switch (kind) {
        case Kind::Welcome:
            if (Rules v; read(r, v)) link.rules = v;
            break;
        case Kind::Progress:
            if (learning::Progress p; read(r, p)) learning::mirror(p);
            break;
        case Kind::Landing:
            if (Breakfall::Landing l; read(r, l)) fall::confirm(id, l);
            break;
        case Kind::Lines: {
            int dimension{};
            if (auto graph = link.lines.add(r, dimension)) zipline::remote(id, dimension, std::move(*graph));
            break;
        }
        case Kind::Sound:
            if (std::uint8_t cue{}; r.get(cue) && r.done() && cue < 2) zipline::remoteSound(cue != 0);
            break;
        default:
            break;
        }
    }
    if (link.rules)
        if (auto const skill = learning::takeRequest(); skill != learning::Skill::None) post(learn(skill));
    (void)player;
    return link.rules;
}

void send(LocalPlayer&, Action a) {
    if (!link.rules) return;
    a.epoch         = link.epoch;
    bool const same = a.epoch == link.last.epoch && a.flags == link.last.flags && a.bonus == link.last.bonus;
    bool const live = a.has(Moving) || a.has(Dodging) || a.has(RollHeld) || a.has(TapHeld);
    // A short heartbeat keeps the server's view fresh without constant traffic.
    if (same && !live && ++link.quiet < 10) return;
    link.quiet = 0;
    link.last  = a;
    a.sequence = ++link.sequence;
    post(encode(a));
}

void use(Use const& click) {
    if (link.rules) post(encode(click));
}
} // namespace parcool::relay
