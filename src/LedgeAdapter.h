#pragma once
#include "Ledge.h"
class LocalPlayer;

namespace parcool::ledge {
Ledge::Result update(LocalPlayer&, Ledge&, Input const&, Motion&, Ledge::Keys const&);
bool move(Player&, obstacle::Vector const& target,bool zipline=false);
}
