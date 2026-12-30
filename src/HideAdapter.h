#pragma once
class LocalPlayer;
class ServerPlayer;
namespace ll::event { inline namespace entity { class ActorHurtEvent; } }
namespace parcool {
namespace render { struct Jumps; }
namespace cover {
void reset();
bool pending();
bool active();
void local(LocalPlayer&,bool allowed,bool land,bool sneak,bool held,render::Jumps&);
void host(ServerPlayer&);
void hurt(ll::event::ActorHurtEvent&);
}
}
