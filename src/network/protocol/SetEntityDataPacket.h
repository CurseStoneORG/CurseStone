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
// SetEntityDataPacket.h — server→client entity metadata (pose flags).
//
// Wire format (protocol 113):
//
//     [zigzag varint] eid
//     [metadata]      unsigned varint entry count, then per entry
//                     (unsigned varint key, unsigned varint type, typed value)
//     — shared per-type value encodings live in writeEntityMetadata()
//       (DataPacket.cpp).
//
// This packet is how the SERVER tells other clients about a pose change.
// All pose bits live in ONE property, PROP_FLAGS (a LONG-typed flag word
// at key 0), so every update has to send the full flag word (sneak bit +
// sprint bit + ...), never a single bit — otherwise the receiving client
// clobbers the sibling bits it already holds. The nametag-show bits (14/15)
// share that word, so a pose broadcast that omits them hides the nametag
// of every body the spawn metadata named.
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <vector>
#include <cstdint>
#include <string>

namespace cursestone::network::protocol {

class CS_API SetEntityDataPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return SET_ENTITY_DATA_PACKET;
    }

    // Value types (the 1.1.x Entity::DATA_TYPE_*).
    static constexpr uint8_t TYPE_BYTE = metadata::TYPE_BYTE;
    static constexpr uint8_t TYPE_SHORT = metadata::TYPE_SHORT;
    static constexpr uint8_t TYPE_INT = metadata::TYPE_INT;
    static constexpr uint8_t TYPE_FLOAT = metadata::TYPE_FLOAT;
    static constexpr uint8_t TYPE_STRING = metadata::TYPE_STRING;
    static constexpr uint8_t TYPE_SLOT = metadata::TYPE_SLOT;
    static constexpr uint8_t TYPE_POS = metadata::TYPE_POS;
    static constexpr uint8_t TYPE_LONG = metadata::TYPE_LONG;
    static constexpr uint8_t TYPE_VECTOR3F = metadata::TYPE_VECTOR3F;

    // Well-known property keys / flag bits (the 1.1.x Entity data table).
    // Entries marked "flag bit" no longer have their own property key: the
    // state rides the named bit inside the PROP_FLAGS long word, callers
    // migrate.
    static constexpr uint8_t PROP_FLAGS = 0; // long flag word
    static constexpr uint8_t FLAG_BIT_ONFIRE = 0;
    static constexpr uint8_t FLAG_BIT_SNEAKING = 1;
    static constexpr uint8_t FLAG_BIT_RIDING = 2;
    static constexpr uint8_t FLAG_BIT_SPRINTING = 3;
    static constexpr uint8_t FLAG_BIT_ACTION = 4;
    static constexpr uint8_t FLAG_BIT_INVISIBLE = 5;
    // Cleared while the head is submerged without water breathing: on a
    // player body this is what makes the 1.1.x client draw the oxygen bar.
    static constexpr uint8_t FLAG_BIT_BREATHING = 33;
    // The lit render state of a primed explosive body (TNT): the 1.1.x
    // client pairs it with PROP_FUSE_LENGTH to pace the white flash.
    static constexpr uint8_t FLAG_BIT_IGNITED = 10;

    // Generic entity properties (the 1.1.x Entity data table).
    static constexpr uint8_t PROP_AIR = 7;    // short, 300 = full
    static constexpr uint8_t PROP_NAMETAG = 4; // string
    // Ticks left before the body detonates (int). The 1.1.x client reads
    // it off a primed TNT to time the fuse flash over the last seconds.
    static constexpr uint8_t PROP_FUSE_LENGTH = 56; // int
    // Nametag visibility is now PROP_FLAGS flag bits 14/15 (always-show /
    // can-show); the old byte property is gone, callers migrate.
    static constexpr uint8_t PROP_SHOW_NAMETAG = 14;
    static constexpr uint8_t PROP_SILENT = 17;        // PROP_FLAGS flag bit
    static constexpr uint8_t PROP_AGEABLE_FLAGS = 11; // PROP_FLAGS flag bit (baby)
    static constexpr uint8_t PROP_NO_AI = 16;         // PROP_FLAGS flag bit
    static constexpr uint8_t PROP_LEAD_HOLDER = 38;   // long, -1 = no leash
    static constexpr uint8_t PROP_LEAD = 28;          // PROP_FLAGS flag bit (leashed)

    // Player-specific metadata (the 1.1.x player data table).
    static constexpr uint8_t PROP_PLAYER_FLAGS = 27;        // byte, bit 1 = SLEEP
    static constexpr uint8_t PROP_PLAYER_BED_POSITION = 29; // pos (block coords)
    static constexpr uint8_t PLAYER_FLAG_SLEEP = 0x02;      // bit 1 mask inside PROP_PLAYER_FLAGS

    // Projectile shooter link (DATA_OWNER_EID — long shooter entity id;
    // arrows and thrown potions carry it inside their AddEntityPacket
    // metadata).
    static constexpr uint8_t PROP_SHOOTER_ID = 5; // long

    // Falling-block render property (DATA_VARIANT — int
    // `blockId | (damage << 8)`, the property the 1.1.x client reads to
    // draw the falling block).
    static constexpr uint8_t PROP_BLOCK_INFO = 2; // int

    // Thrown-potion render property (short potion meta, the property the
    // 1.1.x client reads to draw the thrown bottle).
    static constexpr uint8_t PROP_POTION_ID = 37; // short
    // XP orb carried value (int — the client sizes the orb sprite from it).
    static constexpr uint8_t PROP_XP_ORB_VALUE = 15; // int

    // Effect particle tint (int packed RGB) and ambient marker (byte) —
    // the properties the 1.1.x client reads to draw the swirling potion
    // particles around an affected entity.
    static constexpr uint8_t PROP_POTION_COLOR = 8;   // int
    static constexpr uint8_t PROP_POTION_AMBIENT = 9; // byte

    // Mob pose properties (per-mob-class keys the client models render
    // from): skeleton bow-draw charging and the creeper swell direction
    // (-1/0/1) — the swell progress itself never rides the wire. Semantics
    // are per entity type.
    static constexpr uint8_t PROP_MOB_CHARGING = 22; // byte (skeleton)
    static constexpr uint8_t PROP_SWELL_DIR = 21;    // byte (-1/0/1, creeper)

    // Body render scale (float, 1.0 = vanilla size).
    static constexpr uint8_t PROP_SCALE = 39; // float

    // Shared 1.1.x metadata entry (DataPacket.h).
    using Entry = EntityMetadataEntry;

    int64_t eid = 0;
    std::vector<Entry> entries;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol