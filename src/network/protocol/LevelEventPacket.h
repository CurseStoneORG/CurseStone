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
// Wire format (MCPE 1.1.x, id 0x1a):
//   [1 byte ID 0x1a]
//   [Zigzag VarInt] evid  event code (sound id or particle id, see below)
//   [Float32 LE  ] x      position
//   [Float32 LE  ] y
//   [Float32 LE  ] z
//   [Zigzag VarInt] data  event-specific payload
//
// 1.1.x adds many new event ids on top of the old set (level sound
// events moved to their own packet); the constants below mirror the era
// reference server LevelEventPacket table for this protocol. On 1.1.x the
// break dig sound still rides EVENT_PARTICLE_DESTROY (2001) alongside the
// particle.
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
    // The 1000..1051 range is the reference sound-event set (the era reference
    // LevelEventPacket); the 0.15.10 client routes all of them through
    // Level::handleLevelEvent -> its LevelListeners (verified in the
    // 0.15.10 binary: the packet handler special-cases only the 0x4000
    // particle mask, EVENT_SET_DATA 4000 and EVENT_PLAYERS_SLEEPING 9800).
    static constexpr int16_t EVENT_SOUND_CLICK = 1000;             // random.click (UI / generic click)
    static constexpr int16_t EVENT_SOUND_CLICK_FAIL = 1001;        // click variant (the reference PopSound id)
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
    // Redstone button/lever trigger: the in-world click (the era reference
    // ButtonClickSound). data = 6 is the reference button payload.
    static constexpr int16_t EVENT_REDSTONE_TRIGGER = 3500;
    // Explosion blast sound at the detonation point (era ExplodeSound;
    // the constant is named CAULDRON_EXPLODE there, its only real user is
    // the explosion sound path).
    static constexpr int16_t EVENT_EXPLODE = 3501;
    // Cauldron interactions (the reference SplashSound / GraySplashSound):
    // water fill and take play random.splash variants; the potion and dye
    // events carry their color/state payloads.
    static constexpr int16_t EVENT_CAULDRON_DYE_ARMOR = 3502;
    static constexpr int16_t EVENT_CAULDRON_CLEAN_ARMOR = 3503;
    static constexpr int16_t EVENT_CAULDRON_FILL_POTION = 3504;
    static constexpr int16_t EVENT_CAULDRON_TAKE_POTION = 3505;
    static constexpr int16_t EVENT_CAULDRON_FILL_WATER = 3506;
    static constexpr int16_t EVENT_CAULDRON_TAKE_WATER = 3507;
    static constexpr int16_t EVENT_CAULDRON_ADD_DYE = 3508;
    // Block break progress start/stop (the hand-crack feedback).
    static constexpr int16_t EVENT_BLOCK_START_BREAK = 3600;
    static constexpr int16_t EVENT_BLOCK_STOP_BREAK = 3601;
    // data = the wire value of SET_DATA; only the 0x4000 particle mask,
    // EVENT_SET_DATA and EVENT_PLAYERS_SLEEPING take a raw payload.
    static constexpr int16_t EVENT_SET_DATA = 4000;
    static constexpr int16_t EVENT_PLAYERS_SLEEPING = 9800;
    // ---- Particle event ids (the reference server LevelEventPacket::EVENT_PARTICLE_*) ----
    static constexpr int16_t EVENT_PARTICLE_SHOOT = 2000;          // arrow/bow trail hit
    static constexpr int16_t EVENT_PARTICLE_DESTROY = 2001; // break particle + sound
    // Splash potion shatter: this single event makes the 0.15.10 client play
    // the glass smash sound and draw the colored splash swirl at the position.
    // data = ARGB with a full alpha byte (0xFF000000 | RGB).
    static constexpr int16_t EVENT_PARTICLE_SPLASH = 2002;
    // Enderman despawn puff (teleport/eye submit).
    static constexpr int16_t EVENT_PARTICLE_EYE_DESPAWN = 2003;
    // Mobile mob spawn particle (data = entity type id).
    static constexpr int16_t EVENT_PARTICLE_SPAWN = 2004;
    static constexpr int16_t EVENT_GUARDIAN_CURSE = 2006;          // elder guardian hit
    static constexpr int16_t EVENT_PARTICLE_BLOCK_FORCE_FIELD = 2008;
    static constexpr int16_t EVENT_PARTICLE_PROJECTILE_HIT = 2009;
    static constexpr int16_t EVENT_PARTICLE_ENDERMAN_TELEPORT = 2013;
    // Punch-block particle: data packs block id (low byte) + face id.
    static constexpr int16_t EVENT_PARTICLE_PUNCH_BLOCK = 2014;
    // Generic particle events: evid = EVENT_ADD_PARTICLE_MASK | type, with
    // the type in the low 12 bits (see world/particle/ParticleId.h — e.g.
    // critical particles are 0x4000 | 2). data carries the particle
    // payload (scale / color).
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
    // Pause overlay: data 1 pauses the client game, 0 resumes.
    static constexpr int16_t EVENT_PAUSE_GAME = 3005;

    int16_t evid = 0;
    float x = 0, y = 0, z = 0;
    int32_t data = 0;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
