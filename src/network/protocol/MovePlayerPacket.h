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
// MovePlayerPacket.h — client→server player movement.
//
// Wire format (protocol 113):
//   [1 byte ID 0x10]
//   [zigzag varint] eid
//   [F32 LE]        x
//   [F32 LE]        y
//   [F32 LE]        z
//   [F32 LE]        pitch
//   [F32 LE]        yaw
//   [F32 LE]        bodyYaw    (1.1.x order: pitch, yaw, bodyYaw)
//   [Uint8]         mode       (0=normal, 1=reset, 2=teleport, 3=pitch)
//   [Uint8]         onGround   (0/1)
//   [zigzag varint] ridingEid  (0 when not riding)
//   teleport mode only:
//   [U32 LE]        teleportCause
//   [U32 LE]        teleportItem
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <vector>
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API MovePlayerPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return MOVE_PLAYER_PACKET;
    }

    static constexpr uint8_t MODE_NORMAL = 0;
    static constexpr uint8_t MODE_RESET = 1;
    static constexpr uint8_t MODE_TELEPORT = 2;
    static constexpr uint8_t MODE_PITCH = 3;

    int64_t eid = 0;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float yaw = 0.0f;
    float bodyYaw = 0.0f;
    float pitch = 0.0f;
    uint8_t mode = MODE_NORMAL;
    bool onGround = false;
    // Runtime id of the entity being ridden (0 when on foot).
    int64_t ridingEid = 0;
    // Teleport metadata, serialized only in MODE_TELEPORT.
    int teleportCause = 0;
    int teleportItem = 0;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
