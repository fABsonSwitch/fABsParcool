#pragma once
#include "RelayWire.h"
#include <memory>

class LocalPlayer;
// Client side of a dedicated server that runs ParCool.
namespace parcool::relay {
// Once per client tick before the movement step. Handles arrived messages.
// Returns the server's rules while connected, otherwise nothing.
std::optional<Rules> poll(LocalPlayer& player, std::uint64_t id);
void                 send(LocalPlayer& player, Action action);
void                 use(Use const& click);
// The local state was cleared, for example after changing dimension.
void                 renew() noexcept;
void                 reset() noexcept;
} // namespace parcool::relay
