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
// LevelEventPacket — broadcast particles + sounds to nearby players.
//
// The reference server wire format (protocol 84) — LevelEventPacket::encode:
//   [1 byte ID 0x16]
//   [Int16 BE] evid   event code (sound id or particle id, see below)
//   [Float BE] x      position
//   [Float BE] y
//   [Float BE] z
//   [Int32 BE] data   event-specific payload
//
// NOTE: The reference server `putShort` is big-endian (pack "n"), so `evid` is a 2-byte
// BE signed short — NOT a 4-byte int. This is critical: encoding evid as
// int32 BE shifts every subsequent field by 2 bytes and the client sees
// a garbage evid, which causes particles/sounds to not show up.
//
// IMPORTANT (from the reference server source comment in DestroyBlockParticle):
//   "NOTE: This is also the destroy block SOUND."
// On protocol 84 there is NO separate break-sound packet — sending a single
// LevelEventPacket with evid=EVENT_PARTICLE_DESTROY (2001) plays BOTH the
// particle effect AND the dig sound at the client.
//
// Data encoding (verbatim from the reference server):
//   - For EVENT_PARTICLE_DESTROY: data = blockId | (blockMeta << 12)
//   - For EVENT_SOUND_BLOCK_PLACE: data = blockId  (no meta bits)
//
// Position encoding (verbatim from the reference server):
//   - For break particle: BLOCK CENTER  = x+0.5, y+0.5, z+0.5
//   - For place sound:    BLOCK CORNER  = x, y, z  (no +0.5)
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <vector>
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API LevelEventPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return LEVEL_EVENT_PACKET;
    }

    // ---- Sound event ids (the reference server LevelEventPacket::EVENT_SOUND_*) ----
    // The 1000..1051 range is the reference sound-event set (Genisys
    // LevelEventPacket); the 0.15.10 client routes all of them through
    // Level::handleLevelEvent -> its LevelListeners (verified in the
    // 0.15.10 binary: the packet handler special-cases only the 0x4000
    // particle mask, EVENT_SET_DATA 4000 and EVENT_PLAYERS_SLEEPING 9800).
    static constexpr int16_t EVENT_SOUND_CLICK = 1000;             // random.click (UI / generic click)
    static constexpr int16_t EVENT_SOUND_CLICK_FAIL = 1001;        // click variant (the reference PopSound id on Genisys)
    static constexpr int16_t EVENT_SOUND_SHOOT = 1002;             // bow release (the reference server LaunchSound)
    // Door open/close (the reference server level/sound/DoorSound: EVENT_SOUND_DOOR).
    // Sent as a LevelEventPacket at the door block position; data = pitch*1000
    // (the reference server always passes pitch 0 for doors). This is the sound the
    // wooden door makes when it is toggled open/closed — by hand or by
    // redstone — and the only "door sound" of protocol 84.
    static constexpr int16_t EVENT_SOUND_DOOR = 1003;
    static constexpr int16_t EVENT_SOUND_FIZZ = 1004;              // random.fizz (fire extinguished / gone sour)
    static constexpr int16_t EVENT_SOUND_IGNITE = 1005;            // TNT fuse hiss (the reference TNTPrimeSound)
    static constexpr int16_t EVENT_SOUND_GHAST = 1007;             // mob.ghast moan
    static constexpr int16_t EVENT_SOUND_GHAST_SHOOT = 1008;       // mob.ghast.shooting fireball charge
    static constexpr int16_t EVENT_SOUND_BLAZE_SHOOT = 1009;       // mob.blaze fireball
    static constexpr int16_t EVENT_SOUND_DOOR_BUMP = 1010;         // door bumped (iron door deny)
    static constexpr int16_t EVENT_SOUND_DOOR_CRASH = 1012;        // door crash (locked door kick)
    static constexpr int16_t EVENT_SOUND_ENDERMAN_TELEPORT = 1018; // mob.endermen.portal
    // Anvil: 1020 fires on the anvil's FINAL use (it breaks), NOT when a
    // block breaks — the comment is verbatim from the reference packet.
    static constexpr int16_t EVENT_SOUND_ANVIL_BREAK = 1020;
    static constexpr int16_t EVENT_SOUND_ANVIL_USE = 1021;         // random.anvil_use
    static constexpr int16_t EVENT_SOUND_ANVIL_FALL = 1022;        // random.anvil_land (anvil lands)
    static constexpr int16_t EVENT_SOUND_POP = 1030;               // random.pop (item pickup)
    static constexpr int16_t EVENT_SOUND_PORTAL = 1032;            // portal.trigger
    // Item frame interactions (reference constants; no dedicated
    // reference sound classes — the events go straight on the wire).
    static constexpr int16_t EVENT_SOUND_ITEMFRAME_ADD_ITEM = 1040;
    static constexpr int16_t EVENT_SOUND_ITEMFRAME_REMOVE = 1041;
    static constexpr int16_t EVENT_SOUND_ITEMFRAME_PLACE = 1042;
    static constexpr int16_t EVENT_SOUND_ITEMFRAME_REMOVE_ITEM = 1043;
    static constexpr int16_t EVENT_SOUND_ITEMFRAME_ROTATE_ITEM = 1044;
    static constexpr int16_t EVENT_SOUND_CAMERA = 1050;
    // XP orb pickup ("random.orb" string @ 0x152e885; the 0.15.10 binary
    // broadcasts it via Level::broadcastDimensionEvent with event 1051 at
    // player.pos + 0.5 and data 0 — ExperienceOrb::playerTouch).
    static constexpr int16_t EVENT_SOUND_ORB = 1051;
    // Block place: data = the placed block id (the wire sound resolves
    // from the block, like the dig sound of event 2001).
    static constexpr int16_t EVENT_SOUND_BLOCK_PLACE = 1052;
    // Redstone button/lever trigger: the in-world click (Genisys
    // ButtonClickSound). data = 6 is the reference button payload.
    static constexpr int16_t EVENT_REDSTONE_TRIGGER = 3500;
    // Explosion blast sound at the detonation point (Genisys ExplodeSound;
    // the constant is named CAULDRON_EXPLODE there, its only real user is
    // the explosion sound path).
    static constexpr int16_t EVENT_EXPLODE = 3501;
    // Cauldron water interactions (the reference SplashSound /
    // GraySplashSound): fill and take, playing random.splash variants.
    static constexpr int16_t EVENT_CAULDRON_FILL_WATER = 3506;
    static constexpr int16_t EVENT_CAULDRON_TAKE_WATER = 3507;
    // ---- Particle event ids (the reference server LevelEventPacket::EVENT_PARTICLE_*) ----
    static constexpr int16_t EVENT_PARTICLE_DESTROY = 2001; // break particle + sound
    // Splash potion shatter: this single event makes the 0.15.10 client play
    // the glass smash sound and draw the colored splash swirl at the position.
    // data = ARGB with a full alpha byte (0xFF000000 | RGB).
    static constexpr int16_t EVENT_PARTICLE_SPLASH = 2002;
    // Generic particle events: evid = EVENT_ADD_PARTICLE_MASK | type, with
    // the type in the low 12 bits (protocol 84 — e.g. critical particles
    // are 0x4000 | 2). data carries the particle payload (scale / color).
    static constexpr int16_t EVENT_ADD_PARTICLE_MASK = 0x4000;
    // ---- Weather event ids (the reference implementation LevelEventPacket, MCPE 0.15.10) ----
    // NOTE: on protocol 84 START_THUNDER is 3002 and STOP_RAIN is 3003 —
    // the intuitive order (start=odd, stop=even) is WRONG here and the
    // client silently ignores mis-numbered events.
    // CRITICAL: the client renders NOTHING unless `data` carries a
    // non-zero strength. The reference server always sends
    //   rain:    mt_rand(90000, 110000)
    //   thunder: mt_rand(30000, 40000)
    // A LevelEventPacket with evid=3001 and data=0 is a no-op on the
    // 0.15.10 client (sky stays clear) — that was the original bug.
    static constexpr int16_t EVENT_START_RAIN = 3001;
    static constexpr int16_t EVENT_START_THUNDER = 3002;
    static constexpr int16_t EVENT_STOP_RAIN = 3003;
    static constexpr int16_t EVENT_STOP_THUNDER = 3004;

    int16_t evid = 0;
    float x = 0, y = 0, z = 0;
    int32_t data = 0;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
