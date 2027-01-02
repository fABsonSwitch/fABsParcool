#pragma once
#include "RelayWire.h"
#include "ll/api/network/packet/Packet.h"
#include "mc/deps/core/utility/BinaryStream.h"
#include "mc/deps/core/utility/ReadOnlyBinaryStream.h"

namespace parcool::relay {
// Optional, so players without ParCool can still join and a ParCool client
// can still join a server without it.
template <class Self>
struct Message : ll::network::PacketBase<Self> {
    static constexpr bool Optional = true;
    std::string body;
    void write(::BinaryStream& out) const override { out.writeString(body, nullptr, nullptr); }
    ::Bedrock::Result<void> read(::ReadOnlyBinaryStream& in) override {
        auto text = in.getString(limit);
        if (!text) return nonstd::make_unexpected(std::move(text.error()));
        body = std::move(*text);
        return {};
    }
};
struct ToServer final : Message<ToServer> {
    static constexpr std::string_view CustomPacketId{"fabsparcool:to_server"};
    static constexpr auto Side = ll::network::PacketSide::Server;
    static constexpr uint PacketVersion = protocol;
};
struct ToClient final : Message<ToClient> {
    static constexpr std::string_view CustomPacketId{"fabsparcool:to_client"};
    static constexpr auto Side = ll::network::PacketSide::Client;
    static constexpr uint PacketVersion = protocol;
};
} // namespace parcool::relay
