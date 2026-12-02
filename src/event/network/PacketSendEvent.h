// SPDX-License-Identifier: LGPL-3.0-or-later
// PacketSendEvent — OPTIONAL packet hook, fired from Player::sendPacket
// right before the packet is queued for one player. Cancelling drops the
// packet for that player only.
//
// CAPABILITY GATE: identical to PacketReceiveEvent — the operator flag
// settings.plugin-packet-hooks plus the plugin's cs::registries::
// enablePacketHooks() opt-in. Disarmed cost: one relaxed atomic load.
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

class CS_API PacketSendEvent : public Event, public Cancellable {
  public:
    cursestone::Player* player = nullptr;
    const cursestone::network::protocol::DataPacket* packet = nullptr;

    PacketSendEvent(cursestone::Player* p, const cursestone::network::protocol::DataPacket* pk)
        : player(p), packet(pk) {
    }

    uint8_t packetId() const {
        return packet ? packet->pid() : 0;
    }
    /** @brief Encoded body (without the leading id byte); encoded once on
     *  first call, cached afterwards. */
    const std::vector<uint8_t>& payload() const {
        if (!encodedDone_ && packet) {
            packet->encode(encoded_);
            encodedDone_ = true;
        }
        return encoded_;
    }

    const std::string& eventName() const override {
        static std::string n = "PacketSendEvent";
        return n;
    }

  private:
    mutable std::vector<uint8_t> encoded_;
    mutable bool encodedDone_ = false;
};

} // namespace cursestone::event::network
