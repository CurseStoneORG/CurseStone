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
// LevelSoundEventPacket — the 1.1.x sound channel. Clients emit it for
// every sound they trigger; the server relays each event to the other
// viewers of the same block so nearby players hear it too. Server-side
// emitters that ride this channel (block placement, explosions) build it
// through World::broadcastLevelSoundEvent.
//
// Wire format (protocol 110-113):
//   [Byte] sound id
//   [F32LE x3] position
//   [VarInt] extra data (-1 = none)
//   [VarInt] pitch (1 = default)
//   [Bool] baby sound
//   [Bool] relative volume disabled
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API LevelSoundEventPacket : public DataPacket {
  public:
    // ---- Sound ids (the era reference server LevelSoundEventPacket
    // SOUND_* table; ids 0..107 on the 1.1.x wire) ----
    static constexpr uint8_t SOUND_ITEM_USE_ON = 0;   // interact with a block
    static constexpr uint8_t SOUND_HIT = 1;           // hand punch
    static constexpr uint8_t SOUND_STEP = 2;          // footstep (extraData = block id)
    static constexpr uint8_t SOUND_JUMP = 3;
    static constexpr uint8_t SOUND_BREAK = 4;         // block dig sound (extraData = block id)
    static constexpr uint8_t SOUND_PLACE = 5;         // block place (extraData = block id)
    static constexpr uint8_t SOUND_HEAVY_STEP = 6;
    static constexpr uint8_t SOUND_GALLOP = 7;
    static constexpr uint8_t SOUND_FALL = 8;          // landing thud
    static constexpr uint8_t SOUND_AMBIENT = 9;       // idle mob voice
    static constexpr uint8_t SOUND_AMBIENT_BABY = 10;
    static constexpr uint8_t SOUND_AMBIENT_IN_WATER = 11;
    static constexpr uint8_t SOUND_BREATHE = 12;
    static constexpr uint8_t SOUND_DEATH = 13;        // mob death voice
    static constexpr uint8_t SOUND_DEATH_IN_WATER = 14;
    static constexpr uint8_t SOUND_DEATH_TO_ZOMBIE = 15;
    static constexpr uint8_t SOUND_HURT = 16;         // mob hurt voice
    static constexpr uint8_t SOUND_HURT_IN_WATER = 17;
    static constexpr uint8_t SOUND_MAD = 18;
    static constexpr uint8_t SOUND_BOOST = 19;
    static constexpr uint8_t SOUND_BOW = 20;          // bow release
    static constexpr uint8_t SOUND_SQUISH_BIG = 21;
    static constexpr uint8_t SOUND_SQUISH_SMALL = 22;
    static constexpr uint8_t SOUND_FALL_BIG = 23;     // long-fall damage thud
    static constexpr uint8_t SOUND_FALL_SMALL = 24;
    static constexpr uint8_t SOUND_SPLASH = 25;
    static constexpr uint8_t SOUND_FIZZ = 26;         // water douses fire
    static constexpr uint8_t SOUND_FLAP = 27;
    static constexpr uint8_t SOUND_SWIM = 28;
    static constexpr uint8_t SOUND_DRINK = 29;
    static constexpr uint8_t SOUND_EAT = 30;
    static constexpr uint8_t SOUND_TAKEOFF = 31;
    static constexpr uint8_t SOUND_SHAKE = 32;        // wet shake
    static constexpr uint8_t SOUND_PLOP = 33;
    static constexpr uint8_t SOUND_LAND = 34;
    static constexpr uint8_t SOUND_SADDLE = 35;
    static constexpr uint8_t SOUND_ARMOR = 36;        // equip armor
    static constexpr uint8_t SOUND_ADD_CHEST = 37;    // donkey/mule chest attach
    static constexpr uint8_t SOUND_THROW = 38;
    static constexpr uint8_t SOUND_ATTACK = 39;       // strong attack
    static constexpr uint8_t SOUND_ATTACK_NODAMAGE = 40;
    static constexpr uint8_t SOUND_WARN = 41;
    static constexpr uint8_t SOUND_SHEAR = 42;
    static constexpr uint8_t SOUND_MILK = 43;
    static constexpr uint8_t SOUND_THUNDER = 44;      // thunder rumble
    static constexpr uint8_t SOUND_EXPLODE = 45;      // explosion blast
    static constexpr uint8_t SOUND_FIRE = 46;         // fire crackle
    static constexpr uint8_t SOUND_IGNITE = 47;       // flint-and-steel on TNT
    static constexpr uint8_t SOUND_FUSE = 48;         // TNT fuse hiss
    static constexpr uint8_t SOUND_STARE = 49;
    static constexpr uint8_t SOUND_SPAWN = 50;        // wither spawn roar
    static constexpr uint8_t SOUND_SHOOT = 51;
    static constexpr uint8_t SOUND_BREAK_BLOCK = 52;
    static constexpr uint8_t SOUND_REMEDY = 53;       // cure effect
    static constexpr uint8_t SOUND_UNFECT = 54;       // splash milk cure
    static constexpr uint8_t SOUND_LEVELUP = 55;      // xp level up chime
    static constexpr uint8_t SOUND_BOW_HIT = 56;
    static constexpr uint8_t SOUND_BULLET_HIT = 57;
    static constexpr uint8_t SOUND_EXTINGUISH_FIRE = 58;
    static constexpr uint8_t SOUND_ITEM_FIZZ = 59;    // item burned away
    static constexpr uint8_t SOUND_CHEST_OPEN = 60;
    static constexpr uint8_t SOUND_CHEST_CLOSED = 61;
    static constexpr uint8_t SOUND_SHULKERBOX_OPEN = 62;
    static constexpr uint8_t SOUND_SHULKERBOX_CLOSED = 63;
    static constexpr uint8_t SOUND_POWER_ON = 64;     // button/lever on
    static constexpr uint8_t SOUND_POWER_OFF = 65;
    static constexpr uint8_t SOUND_ATTACH = 66;       // block attached (tripwire hook)
    static constexpr uint8_t SOUND_DETACH = 67;
    static constexpr uint8_t SOUND_DENY = 68;         // interaction denied
    static constexpr uint8_t SOUND_TRIPOD = 69;       // tripwire connect
    static constexpr uint8_t SOUND_POP = 70;          // item pop
    static constexpr uint8_t SOUND_DROP_SLOT = 71;    // inventory drop
    static constexpr uint8_t SOUND_NOTE = 72;         // note block (data = pitch)
    static constexpr uint8_t SOUND_THORNS = 73;       // thorns damage
    static constexpr uint8_t SOUND_PISTON_IN = 74;
    static constexpr uint8_t SOUND_PISTON_OUT = 75;
    static constexpr uint8_t SOUND_PORTAL = 76;       // portal ambient
    static constexpr uint8_t SOUND_WATER = 77;        // water ambient
    static constexpr uint8_t SOUND_LAVA_POP = 78;
    static constexpr uint8_t SOUND_LAVA = 79;         // lava ambient
    static constexpr uint8_t SOUND_BURP = 80;
    static constexpr uint8_t SOUND_BUCKET_FILL_WATER = 81;
    static constexpr uint8_t SOUND_BUCKET_FILL_LAVA = 82;
    static constexpr uint8_t SOUND_BUCKET_EMPTY_WATER = 83;
    static constexpr uint8_t SOUND_BUCKET_EMPTY_LAVA = 84;
    static constexpr uint8_t SOUND_GUARDIAN_FLOP = 85;
    static constexpr uint8_t SOUND_ELDERGUARDIAN_CURSE = 86;
    static constexpr uint8_t SOUND_MOB_WARNING = 87;
    static constexpr uint8_t SOUND_MOB_WARNING_BABY = 88;
    static constexpr uint8_t SOUND_TELEPORT = 89;
    static constexpr uint8_t SOUND_SHULKER_OPEN = 90;
    static constexpr uint8_t SOUND_SHULKER_CLOSE = 91;
    static constexpr uint8_t SOUND_HAGGLE = 92;       // villager trade sounds
    static constexpr uint8_t SOUND_HAGGLE_YES = 93;
    static constexpr uint8_t SOUND_HAGGLE_NO = 94;
    static constexpr uint8_t SOUND_HAGGLE_IDLE = 95;
    static constexpr uint8_t SOUND_CHORUSGROW = 96;
    static constexpr uint8_t SOUND_CHORUSDEATH = 97;
    static constexpr uint8_t SOUND_GLASS = 98;        // glass step/collide
    static constexpr uint8_t SOUND_CAST_SPELL = 99;
    static constexpr uint8_t SOUND_PREPARE_ATTACK = 100; // evocation illager spell prep
    static constexpr uint8_t SOUND_PREPARE_SUMMON = 101;
    static constexpr uint8_t SOUND_PREPARE_WOLOLO = 102; // villager wololo
    static constexpr uint8_t SOUND_FANG = 103;
    static constexpr uint8_t SOUND_CHARGE = 104;
    static constexpr uint8_t SOUND_CAMERA_TAKE_PICTURE = 105;
    static constexpr uint8_t SOUND_DEFAULT = 106;     // client fallback sound
    static constexpr uint8_t SOUND_UNDEFINED = 107;

    uint8_t pid() const override {
        return LEVEL_SOUND_EVENT_PACKET;
    }

    uint8_t sound = 0;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    int32_t extraData = -1;
    int32_t pitch = 1;
    bool babySound = false;
    bool relativeVolumeDisabled = false;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
