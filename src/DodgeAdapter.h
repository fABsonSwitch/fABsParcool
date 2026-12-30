#pragma once

#include "Dodge.h"

class LocalPlayer;
class ServerPlayer;

namespace parcool::dodge {

bool start() noexcept;
bool stop() noexcept;
void reset() noexcept;
// Call after Dodge::step and on the matching host tick. Only the local
// prediction writes velocity. The integrated host owns damage decisions.
void local(LocalPlayer&, Dodge const&) noexcept;
void host(ServerPlayer&, bool control) noexcept;

} // namespace parcool::dodge
