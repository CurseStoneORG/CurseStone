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
// Wire format (protocol 84) — the 0.15.0 reference server
// SetEntityDataPacket::encode + Binary::writeMetadata():
//
//     [Int64 BE] eid
//     [metadata] entries (see below)
//
// and the metadata block serialises each entry as
//
//     [Byte] key = (type << 5) | (index & 0x1F)   // type in top 3 bits
//     [..]   value bytes, per type
//     ...
//     [Byte] 0x7f                                 // terminator
//
// This packet is how the SERVER tells other clients about a pose change.
// the 0.15 reference server itself never sends it for sneaking (its Player::setSneaking()
// is local-only — see Player, which only flips the local
// property), which is exactly why this server's players were invisible to
// each other while crouching. The reference here is the era reference's *metadata
// encoding* plus the vanilla semantic of Entity::DATA_FLAGS.
//
// The pose bits we care about (the era reference Entity):
//     DATA_FLAGS    = 0   (byte)   -- bit 1 = SNEAKING, bit 3 = SPRINTING
//
// They all live in the SAME property, so every update has to send the full
// byte (sneak bit + sprint bit), never just one of the bits — otherwise we
// would clobber the other bit on the receiving client.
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

    // Value types (the era reference Entity::DATA_TYPE_*).
    static constexpr uint8_t TYPE_BYTE = 0;
    static constexpr uint8_t TYPE_SHORT = 1;
    static constexpr uint8_t TYPE_INT = 2;
    static constexpr uint8_t TYPE_FLOAT = 3;
    static constexpr uint8_t TYPE_STRING = 4;
    static constexpr uint8_t TYPE_SLOT = 5;
    static constexpr uint8_t TYPE_POS = 6;
    static constexpr uint8_t TYPE_LONG = 7;

    // Metadata terminator byte (the era reference Binary::writeMetadata).
    static constexpr uint8_t TERMINATOR = 0x7F;

    // Well-known property indices / flag bits (the era reference Entity).
    static constexpr uint8_t PROP_FLAGS = 0; // byte
    static constexpr uint8_t FLAG_BIT_ONFIRE = 0;
    static constexpr uint8_t FLAG_BIT_SNEAKING = 1;
    static constexpr uint8_t FLAG_BIT_RIDING = 2;
    static constexpr uint8_t FLAG_BIT_SPRINTING = 3;
    static constexpr uint8_t FLAG_BIT_ACTION = 4;
    static constexpr uint8_t FLAG_BIT_INVISIBLE = 5;

    // Generic entity properties (the era reference Entity, protocol 84).
    static constexpr uint8_t PROP_AIR = 1;           // short, 300 = full
    static constexpr uint8_t PROP_NAMETAG = 2;       // string
    static constexpr uint8_t PROP_SHOW_NAMETAG = 3;  // byte, 1 = visible
    static constexpr uint8_t PROP_SILENT = 4;        // byte
    static constexpr uint8_t PROP_AGEABLE_FLAGS = 14; // byte, bit 0 = baby
    static constexpr uint8_t PROP_NO_AI = 15;        // byte
    static constexpr uint8_t PROP_LEAD_HOLDER = 23;  // long, -1 = no leash
    static constexpr uint8_t PROP_LEAD = 24;         // byte

    // Player-specific metadata (the reference server entity/Human,
    // protocol 84 — note these indices DIFFER from the newer era reference
    // multi-protocol tables: on protocol 84 the sleeping flags live at
    // 16/17, not 28/29).
    static constexpr uint8_t PROP_PLAYER_FLAGS = 16;        // byte, bit 1 = SLEEP
    static constexpr uint8_t PROP_PLAYER_BED_POSITION = 17; // pos (3 x int32 LE)
    static constexpr uint8_t PLAYER_FLAG_SLEEP = 1 << 1;    // mask inside PROP_PLAYER_FLAGS

    // Projectile shooter link (the reference server Projectile:
    // DATA_SHOOTER_ID = 17 — long shooter entity id; arrows and thrown
    // potions carry it inside their AddEntityPacket metadata).
    // NOTE: index 17 doubles as PROP_PLAYER_BED_POSITION for players —
    // the semantics are per entity type, exactly like index 16 above.
    static constexpr uint8_t PROP_SHOOTER_ID = 17; // long

    // Falling-block render property (the reference server FallingSand:
    // `const DATA_BLOCK_INFO = 20` — int `blockId | (damage << 8)`,
    // the property the 0.15.10 client reads to draw the falling block).
    static constexpr uint8_t PROP_BLOCK_INFO = 20; // int

    // Thrown-potion render property (the reference server ThrownPotion:
    // `const DATA_POTION_ID = 16` — short potion meta, the property the
    // 0.15.10 client reads to draw the thrown bottle).
    static constexpr uint8_t PROP_POTION_ID = 16; // short
    // XP orb carried value: the 0.15.10 client reads
    // SynchedEntityData::getInt(11) to size the orb sprite and
    // ExperienceOrb::playerTouch hands it to Player::addExperience.
    static constexpr uint8_t PROP_XP_ORB_VALUE = 11; // int

    // Effect particle tint (the reference server Entity:
    // DATA_POTION_COLOR = 7 int packed RGB, DATA_POTION_AMBIENT = 8
    // byte — the properties the 0.15.10 client reads to draw the
    // swirling potion particles around an affected entity).
    static constexpr uint8_t PROP_POTION_COLOR = 7;   // int
    static constexpr uint8_t PROP_POTION_AMBIENT = 8; // byte

    // Mob pose properties (read back from the 0.15.10 client binary; the
    // per-mob-class data keys the client models render from):
    //   Skeleton/SkeletonModel::prepareMobModel reads getInt8(5) into the
    //   bow-draw bool — the era Skeleton::normalTick writes it SERVER-side
    //   (the Level::isClientSide == false half) as (getTarget() != null).
    //   Creeper/Creeper::normalTick keeps swell direction (16), progress
    //   (17) and the previous progress (18) as bytes: the client model
    //   lerps(old, swell) to scale + flash the body while the fuse runs.
    // Semantics are per entity type, like indices 16/17 above.
    static constexpr uint8_t PROP_MOB_CHARGING = 5; // byte (skeleton)
    static constexpr uint8_t PROP_SWELL_DIR = 16;   // byte (-1/0/1, creeper)
    static constexpr uint8_t PROP_SWELL = 17;       // byte 0..30, creeper
    static constexpr uint8_t PROP_SWELL_OLD = 18;   // byte 0..30, creeper

    struct Entry {
        uint8_t index = 0;
        uint8_t type = TYPE_BYTE;
        int64_t ival = 0;               // BYTE / SHORT / INT / LONG
        float fval = 0.0f;              // FLOAT
        std::string sval;               // STRING
        int32_t px = 0, py = 0, pz = 0; // POS (block coordinates)
    };

    int64_t eid = 0;
    std::vector<Entry> entries;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol