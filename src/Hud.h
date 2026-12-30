#pragma once
class IClientInstance;
namespace parcool::hud {
bool start();
bool stop();
void reset();
void open();
bool visible();
bool key(int code,bool down);
void tick(IClientInstance& client,bool input,int stamina,int maximum,bool exhausted,bool infinite,bool playable,float status=-1);
}
