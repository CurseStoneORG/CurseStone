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
// Sound — out-of-line key function (anchors the vtable for the SDK) and
// the compile-time parity proof between sound::SoundId and the wire
// constants the packet actually carries.
#include "Sound.h"
#include "network/protocol/LevelEventPacket.h"
#include "network/protocol/LevelSoundEventPacket.h"

namespace cursestone::world::sound {

// sound::SoundId must agree with the packet constants on every id: the
// wire home is the packet, this enum is the typed view. The 0..107 ids
// assert against LevelSoundEventPacket, the 1000+ events against
// LevelEventPacket.
static_assert(SOUND_CLICK == cursestone::network::protocol::LevelEventPacket::EVENT_SOUND_CLICK);
static_assert(SOUND_CLICK_FAIL == cursestone::network::protocol::LevelEventPacket::EVENT_SOUND_CLICK_FAIL);
static_assert(SOUND_SHOOT == cursestone::network::protocol::LevelEventPacket::EVENT_SOUND_SHOOT);
static_assert(SOUND_DOOR == cursestone::network::protocol::LevelEventPacket::EVENT_SOUND_DOOR);
static_assert(SOUND_FIZZ == cursestone::network::protocol::LevelEventPacket::EVENT_SOUND_FIZZ);
static_assert(SOUND_IGNITE == cursestone::network::protocol::LevelEventPacket::EVENT_SOUND_IGNITE);
static_assert(SOUND_GHAST == cursestone::network::protocol::LevelEventPacket::EVENT_SOUND_GHAST);
static_assert(SOUND_GHAST_SHOOT == cursestone::network::protocol::LevelEventPacket::EVENT_SOUND_GHAST_SHOOT);
static_assert(SOUND_BLAZE_SHOOT == cursestone::network::protocol::LevelEventPacket::EVENT_SOUND_BLAZE_SHOOT);
static_assert(SOUND_DOOR_BUMP == cursestone::network::protocol::LevelEventPacket::EVENT_SOUND_DOOR_BUMP);
static_assert(SOUND_DOOR_CRASH == cursestone::network::protocol::LevelEventPacket::EVENT_SOUND_DOOR_CRASH);
static_assert(SOUND_ENDERMAN_TELEPORT == cursestone::network::protocol::LevelEventPacket::EVENT_SOUND_ENDERMAN_TELEPORT);
static_assert(SOUND_ANVIL_BREAK == cursestone::network::protocol::LevelEventPacket::EVENT_SOUND_ANVIL_BREAK);
static_assert(SOUND_ANVIL_USE == cursestone::network::protocol::LevelEventPacket::EVENT_SOUND_ANVIL_USE);
static_assert(SOUND_ANVIL_FALL == cursestone::network::protocol::LevelEventPacket::EVENT_SOUND_ANVIL_FALL);
static_assert(SOUND_POP == cursestone::network::protocol::LevelEventPacket::EVENT_SOUND_POP);
static_assert(SOUND_PORTAL == cursestone::network::protocol::LevelEventPacket::EVENT_SOUND_PORTAL);
static_assert(SOUND_ITEMFRAME_ADD_ITEM == cursestone::network::protocol::LevelEventPacket::EVENT_SOUND_ITEMFRAME_ADD_ITEM);
static_assert(SOUND_ITEMFRAME_REMOVE == cursestone::network::protocol::LevelEventPacket::EVENT_SOUND_ITEMFRAME_REMOVE);
static_assert(SOUND_ITEMFRAME_PLACE == cursestone::network::protocol::LevelEventPacket::EVENT_SOUND_ITEMFRAME_PLACE);
static_assert(SOUND_ITEMFRAME_REMOVE_ITEM == cursestone::network::protocol::LevelEventPacket::EVENT_SOUND_ITEMFRAME_REMOVE_ITEM);
static_assert(SOUND_ITEMFRAME_ROTATE_ITEM == cursestone::network::protocol::LevelEventPacket::EVENT_SOUND_ITEMFRAME_ROTATE_ITEM);
static_assert(SOUND_CAMERA == cursestone::network::protocol::LevelEventPacket::EVENT_SOUND_CAMERA);
static_assert(SOUND_ORB == cursestone::network::protocol::LevelEventPacket::EVENT_SOUND_ORB);
static_assert(SOUND_REDSTONE_TRIGGER == cursestone::network::protocol::LevelEventPacket::EVENT_REDSTONE_TRIGGER);
static_assert(SOUND_TOTEM == cursestone::network::protocol::LevelEventPacket::EVENT_SOUND_TOTEM);
static_assert(SOUND_CAULDRON_EXPLODE == cursestone::network::protocol::LevelEventPacket::EVENT_CAULDRON_EXPLODE);
static_assert(SOUND_CAULDRON_FILL_WATER == cursestone::network::protocol::LevelEventPacket::EVENT_CAULDRON_FILL_WATER);
static_assert(SOUND_CAULDRON_TAKE_WATER == cursestone::network::protocol::LevelEventPacket::EVENT_CAULDRON_TAKE_WATER);
static_assert(SOUND_PLACE == cursestone::network::protocol::LevelSoundEventPacket::SOUND_PLACE);
static_assert(SOUND_EXPLODE == cursestone::network::protocol::LevelSoundEventPacket::SOUND_EXPLODE);

Sound::~Sound() = default;

} // namespace
