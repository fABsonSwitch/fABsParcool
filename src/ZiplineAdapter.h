#pragma once
#include "ZiplineConnections.h"
#include <memory>

class ServerPlayer;
class LocalPlayer;
namespace parcool::zipline {
struct Display {
    std::uint64_t actor;
    int dimension;
    Connections graph;
};
std::shared_ptr<Display const> snapshot();
bool start();
bool stop();
void reset();
void hostTick(ServerPlayer& player,bool enabled);
void clientTick(LocalPlayer& player);
}
