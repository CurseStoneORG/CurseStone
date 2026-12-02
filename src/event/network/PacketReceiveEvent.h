// SPDX-License-Identifier: LGPL-3.0-or-later
// PacketReceiveEvent — OPTIONAL packet hook, fired from the main thread
// when a connected player's client packet reaches the dispatcher and
// BEFORE the server applies it. Cancelling drops the packet silently
// (no resync, no log).
//
// CAPABILITY GATE: the event only fires when (a) the operator enabled
// settings.plugin-packet-hooks in cursestone.yml AND (b) the plugin
// opted in through cs::registries::enablePacketHooks(). When nobody is
// armed the fire point costs one relaxed atomic load.
//
// Payload access is lazy: payload() encodes the packet body once into a
// local buffer (read-only view; this API never rewrites packets).
#pragma once
#include "cursestone/CsExport.h"
#include "../Event.h"
#include "../Cancellable.h"
#include "network/protocol/DataPacket.h"
#include <cstdint>
#include <vector>

namespace cursestone {
class CS_API Player;
}

namespace cursestone::event::network {

class CS_API PacketReceiveEvent : public Event, public Cancellable {
  public:
    cursestone::Player* player = nullptr;
    const cursestone::network::protocol::DataPacket* packet = nullptr;

    PacketReceiveEvent(cursestone::Player* p, const cursestone::network::protocol::DataPacket* pk)
        : player(p), packet(pk) {
    }

    /** @brief The protocol packet id (DataPacket::pid()). */
    uint8_t packetId() const {
        return packet ? packet->pid() : 0;
    }
    /** @brief Encoded body (without the leading id byte); encoded once on
     *  first call, cached afterwards. Empty when no packet is attached. */
    const std::vector<uint8_t>& payload() const {
        if (!encodedDone_ && packet) {
            packet->encode(encoded_);
            encodedDone_ = true;
        }
        return encoded_;
    }

    const std::string& eventName() const override {
        static std::string n = "PacketReceiveEvent";
        return n;
    }

  private:
    mutable std::vector<uint8_t> encoded_;
    mutable bool encodedDone_ = false;
};

} // namespace cursestone::event::network
