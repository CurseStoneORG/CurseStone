/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| |   | | | | '__/ __|/ _ \`--. \ __/ _ \| '_ \ / _ \
| \__/\ |_| | |  |  \__ \  __/\__/ / || (_) | | | |  __/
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
// Sends a non-player entity spawn packet to the client.
//
// Protocol 113 wire format:
//   [zigzag varint x2] Entity ID (EntityUniqueID then EntityRuntimeID;
//             the class keeps one eid field, written for both)
//   [unsigned varint]  Entity type
//   [F32 LE]           Position (x, y, z)
//   [F32 LE]           Velocity (x, y, z)
//   [F32 LE]           Pitch, then yaw (plain degrees, no byte packing)
//   [unsigned varint]  Attribute count (0 — empty attributes block)
//   [metadata]         entry count + typed entries (writeEntityMetadata)
//   [unsigned varint]  Link count (0)
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include "SetEntityDataPacket.h" // Entity metadata entries.
#include <vector>
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API AddEntityPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return ADD_ENTITY_PACKET;
    }

    // Entity network IDs for protocol 113.
    static constexpr int32_t TYPE_LIGHTNING = 93;
    static constexpr int32_t TYPE_ARROW = 80;
    static constexpr int32_t TYPE_THROWN_POTION = 86;
    static constexpr int32_t TYPE_FALLING_BLOCK = 66;
    static constexpr int32_t TYPE_PRIMED_TNT = 65;
    // Thrown experience bottle (ExperiencePotion::getEntityTypeId @ 0x00c1c0cc)
    // and XP orb (ExperienceOrb::getEntityTypeId @ 0x00be8730).
    static constexpr int32_t TYPE_EXP_BOTTLE = 68;
    static constexpr int32_t TYPE_XP_ORB = 69;
    // Dropped item entity. With item id 0 the client renders nothing but
    // the nametag — the invisible carrier the floating text particle rides
    // on (see World::spawnFloatingText).
    static constexpr int32_t TYPE_ITEM_ENTITY = 64;

    int64_t eid = 0;
    int32_t type = 0;
    float x = 0, y = 0, z = 0;
    float speedX = 0, speedY = 0, speedZ = 0;
    float yaw = 0, pitch = 0;
    // Spawn metadata encoded as the shared count + typed-entry block.
    // Falling blocks include PROP_BLOCK_INFO to identify the rendered
    // block; the empty list serializes as a bare zero count.
    std::vector<SetEntityDataPacket::Entry> metadata;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
