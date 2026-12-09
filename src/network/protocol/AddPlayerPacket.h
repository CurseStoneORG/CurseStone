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
// AddPlayerPacket.h — server→clients broadcast when a player enters view.
//
// Wire format (protocol 113):
//   [UUID]    identity — 4 little-endian i32 in part1, part0, part3,
//             part2 order (PacketWriter::writeUuid; the stored 16 raw
//             bytes are the canonical-form UUID bytes, same layout the
//             PlayerList entry and the login identity use)
//   [String]  username (varint length + bytes)
//   [zigzag varint x2] eid — EntityUniqueID then EntityRuntimeID (the
//             class keeps one eid field, written for both)
//   [F32 LE]  x, y, z
//   [F32 LE]  speedX, speedY, speedZ
//   [F32 LE]  pitch, headYaw, yaw  (note the 1.1.x field order)
//   [Slot]    held item — viewers render it from the very first spawn
//             packet (writeItemSlot; an empty stack serializes as one
//             zero varint)
//   [metadata] entry count + typed entries (writeEntityMetadata)
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <vector>
#include <cstdint>
#include <string>
#include <array>

namespace cursestone::network::protocol {

class CS_API AddPlayerPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return ADD_PLAYER_PACKET;
    }

    // 16 raw canonical-form UUID bytes; encode() rewrites them into the
    // 1.1.x LE-i32 wire order. Callers fill these via Player::parseUuidBytes.
    std::array<uint8_t, 16> uuid{};
    std::string username;
    int64_t eid = 0;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float speedX = 0.0f;
    float speedY = 0.0f;
    float speedZ = 0.0f;
    float yaw = 0.0f;
    float headYaw = 0.0f;
    float pitch = 0.0f;
    // Held item carried in the spawn packet (id 0 = empty slot).
    int16_t itemId = 0;
    uint8_t itemCount = 0;
    int16_t itemDamage = 0;
    std::string itemNbt;
    // Spawn metadata the client applies with the body (nametag, flags...).
    std::vector<EntityMetadataEntry> entries;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
