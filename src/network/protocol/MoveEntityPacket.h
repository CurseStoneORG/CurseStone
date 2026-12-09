/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| |   | | | | '__/ __|/ _ \`--. \ __/ _ \| '_ \ / _ \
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
// MoveEntityPacket.h — server→clients entity teleport/movement broadcast.
//
// Wire format (protocol 113):
//   [1 byte ID 0x0f]
//   [zigzag varint] eid
//   [F32 LE]        x
//   [F32 LE]        y
//   [F32 LE]        z
//   [Uint8]         pitch    (angle * 256 / 360 → byte)
//   [Uint8]         headYaw
//   [Uint8]         yaw      (note the pitch/headYaw/yaw byte order)
//   [Uint8]         onGround (0/1)
//   [Uint8]         teleported (0/1)
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <vector>
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API MoveEntityPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return MOVE_ENTITY_PACKET;
    }

    int64_t eid = 0;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float yaw = 0.0f;
    float headYaw = 0.0f;
    float pitch = 0.0f;
    bool onGround = false;
    // True when this move is a teleport (dimension/respawn style reset);
    // the 1.1.x client suppresses interpolation for teleported moves.
    bool teleported = false;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
