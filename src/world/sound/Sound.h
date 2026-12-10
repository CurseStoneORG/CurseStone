/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| \__/\ |_| | |  \__ \  __/\__\___/|_| |_|\___/
 \____/\__,_|_|  |___/\___\____/ \__\___/|_| |_|\___/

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
// Sound — the reference server's level/sound hierarchy, one class per
// sound (world/sound/*.h), delivered by World::addSound. The ids are the
// era reference packet constants: sounds 0..107 (block placement,
// explosion) ride the 1.1.x LevelSoundEventPacket channel, the 1000+
// events ride LevelEventPacket — World::addSound routes on that split.
//
// LevelEventPacket pitch packs on the wire exactly like the reference
// GenericSound::encode:
//   data = (int) (pitch * 1000)     with pitch 0 = the client default.
// The sound event channel carries its own int pitch (1 = client default)
// and an extraData payload instead; BlockPlaceSound uses it for the
// placed block id and overrides wireData() accordingly.
#pragma once
#include "cursestone/CsExport.h"
#include "world/Position.h"
#include <cstdint>
namespace cursestone::world::sound {

// Sound ids (== the network::protocol packet constants; Sound.cpp
// static_asserts every row against the packet constants so the surfaces
// cannot drift).
enum SoundId : uint32_t {
    // ---- 1.1.x LevelSoundEventPacket channel ----
    SOUND_PLACE = 5,    // block place (extraData = block id)
    SOUND_EXPLODE = 45, // explosion blast
    // ---- LevelEventPacket events ----
    SOUND_CLICK = 1000,
    SOUND_CLICK_FAIL = 1001,
    SOUND_SHOOT = 1002,
    SOUND_DOOR = 1003,
    SOUND_FIZZ = 1004,
    SOUND_IGNITE = 1005,
    SOUND_GHAST = 1007,
    SOUND_GHAST_SHOOT = 1008,
    SOUND_BLAZE_SHOOT = 1009,
    SOUND_DOOR_BUMP = 1010,
    SOUND_DOOR_CRASH = 1012,
    SOUND_ENDERMAN_TELEPORT = 1018,
    SOUND_ANVIL_BREAK = 1020,
    SOUND_ANVIL_USE = 1021,
    SOUND_ANVIL_FALL = 1022,
    SOUND_POP = 1030,
    SOUND_PORTAL = 1032,
    SOUND_ITEMFRAME_ADD_ITEM = 1040,
    SOUND_ITEMFRAME_REMOVE = 1041,
    SOUND_ITEMFRAME_PLACE = 1042,
    SOUND_ITEMFRAME_REMOVE_ITEM = 1043,
    SOUND_ITEMFRAME_ROTATE_ITEM = 1044,
    SOUND_CAMERA = 1050,
    SOUND_ORB = 1051,
    SOUND_TOTEM = 1052,
    SOUND_REDSTONE_TRIGGER = 3500,
    SOUND_CAULDRON_EXPLODE = 3501,
    SOUND_CAULDRON_FILL_WATER = 3506,
    SOUND_CAULDRON_TAKE_WATER = 3507,
};

class CS_API Sound {
  public:
    Sound(SoundId id, Position pos, float pitch = 0.0f)
        : id_(id), pos_(pos), pitch_(pitch) {
    }
    virtual ~Sound();

    uint32_t id() const {
        return (uint32_t)id_;
    }
    const Position& position() const {
        return pos_;
    }
    float pitch() const {
        return pitch_;
    }
    void setPitch(float pitch) {
        pitch_ = pitch;
    }

    // The LevelEventPacket data field this sound travels with. The base
    // packs the pitch like the reference GenericSound; event-specific
    // payloads (block place id, redstone trigger state) override it.
    virtual int32_t wireData() const {
        return (int32_t)(pitch_ * 1000.0f);
    }

  private:
    SoundId id_;
    Position pos_;
    float pitch_;
};
} // namespace
