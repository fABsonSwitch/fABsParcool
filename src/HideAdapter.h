#pragma once
class LocalPlayer;
class ServerPlayer;
struct AABBShapeComponent;
struct StateVectorComponent;
namespace ll::event { inline namespace entity { class ActorHurtEvent; } }
namespace parcool {
namespace render { struct Jumps; }
namespace cover {
bool start();
bool stop();
bool startView();
bool stopView();
bool startScan();
bool stopScan();
bool startCandidate();
bool stopCandidate();
bool anchored(AABBShapeComponent const&,StateVectorComponent const&) noexcept;
void reset();
bool pending();
bool active();
void local(LocalPlayer&,bool allowed,bool land,bool sneak,bool held,render::Jumps&);
void host(ServerPlayer&);
void settle(ServerPlayer&);
void forgetAir();
void hurt(ll::event::ActorHurtEvent&);
}
}
