/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| \__/\ |_| | |  \__ \  __/ _ \`--. \ __/ _ \| '_ \ / _ \
| \__/\ |_| | |  \__ \  __/\__/ / || (_) | | | |  __/
 \____/\__,_|_|  |___/\___\____/ \__\___/|_| |_|\___|

 * CurseStone | Open Source Server Software
 *
 * Copyright (C) 2026 CurseStoneORG
 *
 * Developed by CurseStoneORG.
 * Built for an open and extensible Minecraft server ecosystem.
 *
 * Licensed under the GNU Lesser General Public License v3.0 or later.
 * You may study, modify, and redistribute this software under its license.
 *
 * License: https://www.gnu.org/licenses/lgpl-3.0.html
 * Repository: https://github.com/CurseStoneORG/CurseStone
 *
 */
// SPDX-License-Identifier: LGPL-3.0-or-later
// EventPacket.h — clientbound achievement/telemetry event: the client
// shows the achievement toast from TYPE_ACHIEVEMENT_AWARDED and feeds
// the other types into its own local statistics.
//
// Wire format (MCPE 1.1.x, id 0x41):
//   [1 byte ID 0x41]
//   [VarInt]           entityRuntimeId
//   [VarInt]           eventData
//   [Byte]             event type
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API EventPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return EVENT_PACKET;
    }

    // The 1.1.x event type table.
    static constexpr uint8_t TYPE_ACHIEVEMENT_AWARDED = 0;
    static constexpr uint8_t TYPE_ENTITY_INTERACT = 1;
    static constexpr uint8_t TYPE_PORTAL_BUILT = 2;
    static constexpr uint8_t TYPE_PORTAL_USED = 3;
    static constexpr uint8_t TYPE_MOB_KILLED = 4;
    static constexpr uint8_t TYPE_CAULDRON_USED = 5;
    static constexpr uint8_t TYPE_PLAYER_DEATH = 6;
    static constexpr uint8_t TYPE_BOSS_KILLED = 7;
    static constexpr uint8_t TYPE_AGENT_COMMAND = 8;
    static constexpr uint8_t TYPE_AGENT_CREATED = 9;

    int64_t eid = 0;
    int32_t eventData = 0;
    uint8_t type = TYPE_ACHIEVEMENT_AWARDED;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
