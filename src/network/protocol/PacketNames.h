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
// PacketNames.h — MCPE 1.1.x (protocol 113) packet id -> human-readable name.
//
// One shared table for every diagnostic surface (Diagnostics global ring,
// PacketSanitizer violation logs, PacketForensics dumps). A crash log that
// prints "MovePlayer" instead of "0x13" is the difference between reading
// the lead in one line and grepping a header.
#pragma once

#include "Info.h"

namespace cursestone::network::protocol {

// Human-readable name for an MCPE 1.1.x packet id. Falls back to "UNKNOWN".
inline const char* packetName(uint8_t pid) {
    switch (pid) {
    case LOGIN_PACKET:
        return "Login";
    case PLAY_STATUS_PACKET:
        return "PlayStatus";
    case SERVER_TO_CLIENT_HANDSHAKE:
        return "ServerToClientHandshake";
    case CLIENT_TO_SERVER_HANDSHAKE:
        return "ClientToServerHandshake";
    case DISCONNECT_PACKET:
        return "Disconnect";
    case BATCH_PACKET:
        return "Batch";
    case RESOURCE_PACKS_INFO_PACKET:
        return "ResourcePacksInfo";
    case RESOURCE_PACK_STACK_PACKET:
        return "ResourcePackStack";
    case RESOURCE_PACK_CLIENT_RESPONSE_PACKET:
        return "ResourcePackClientResponse";
    case TEXT_PACKET:
        return "Text";
    case SET_TIME_PACKET:
        return "SetTime";
    case START_GAME_PACKET:
        return "StartGame";
    case ADD_PLAYER_PACKET:
        return "AddPlayer";
    case ADD_ENTITY_PACKET:
        return "AddEntity";
    case REMOVE_ENTITY_PACKET:
        return "RemoveEntity";
    case ADD_ITEM_ENTITY_PACKET:
        return "AddItemEntity";
    case ADD_HANGING_ENTITY_PACKET:
        return "AddHangingEntity";
    case TAKE_ITEM_ENTITY_PACKET:
        return "TakeItemEntity";
    case MOVE_ENTITY_PACKET:
        return "MoveEntity";
    case MOVE_PLAYER_PACKET:
        return "MovePlayer";
    case RIDER_JUMP_PACKET:
        return "RiderJump";
    case REMOVE_BLOCK_PACKET:
        return "RemoveBlock";
    case UPDATE_BLOCK_PACKET:
        return "UpdateBlock";
    case ADD_PAINTING_PACKET:
        return "AddPainting";
    case EXPLODE_PACKET:
        return "Explode";
    case LEVEL_SOUND_EVENT_PACKET:
        return "LevelSoundEvent";
    case LEVEL_EVENT_PACKET:
        return "LevelEvent";
    case BLOCK_EVENT_PACKET:
        return "BlockEvent";
    case ENTITY_EVENT_PACKET:
        return "EntityEvent";
    case MOB_EFFECT_PACKET:
        return "MobEffect";
    case UPDATE_ATTRIBUTES_PACKET:
        return "UpdateAttributes";
    case MOB_EQUIPMENT_PACKET:
        return "MobEquipment";
    case MOB_ARMOR_EQUIPMENT_PACKET:
        return "MobArmorEquipment";
    case INTERACT_PACKET:
        return "Interact";
    case BLOCK_PICK_REQUEST_PACKET:
        return "BlockPickRequest";
    case USE_ITEM_PACKET:
        return "UseItem";
    case PLAYER_ACTION_PACKET:
        return "PlayerAction";
    case ENTITY_FALL_PACKET:
        return "EntityFall";
    case HURT_ARMOR_PACKET:
        return "HurtArmor";
    case SET_ENTITY_DATA_PACKET:
        return "SetEntityData";
    case SET_ENTITY_MOTION_PACKET:
        return "SetEntityMotion";
    case SET_ENTITY_LINK_PACKET:
        return "SetEntityLink";
    case SET_HEALTH_PACKET:
        return "SetHealth";
    case SET_SPAWN_POSITION_PACKET:
        return "SetSpawnPosition";
    case ANIMATE_PACKET:
        return "Animate";
    case RESPAWN_PACKET:
        return "Respawn";
    case DROP_ITEM_PACKET:
        return "DropItem";
    case INVENTORY_ACTION_PACKET:
        return "InventoryAction";
    case CONTAINER_OPEN_PACKET:
        return "ContainerOpen";
    case CONTAINER_CLOSE_PACKET:
        return "ContainerClose";
    case CONTAINER_SET_SLOT_PACKET:
        return "ContainerSetSlot";
    case CONTAINER_SET_DATA_PACKET:
        return "ContainerSetData";
    case CONTAINER_SET_CONTENT_PACKET:
        return "ContainerSetContent";
    case CRAFTING_DATA_PACKET:
        return "CraftingData";
    case CRAFTING_EVENT_PACKET:
        return "CraftingEvent";
    case ADVENTURE_SETTINGS_PACKET:
        return "AdventureSettings";
    case BLOCK_ENTITY_DATA_PACKET:
        return "BlockEntityData";
    case PLAYER_INPUT_PACKET:
        return "PlayerInput";
    case FULL_CHUNK_DATA_PACKET:
        return "FullChunkData";
    case SET_COMMANDS_ENABLED_PACKET:
        return "SetCommandsEnabled";
    case SET_DIFFICULTY_PACKET:
        return "SetDifficulty";
    case CHANGE_DIMENSION_PACKET:
        return "ChangeDimension";
    case SET_PLAYER_GAMETYPE_PACKET:
        return "SetPlayerGameType";
    case PLAYER_LIST_PACKET:
        return "PlayerList";
    case SIMPLE_EVENT_PACKET:
        return "SimpleEvent";
    case EVENT_PACKET:
        return "Event";
    case SPAWN_EXPERIENCE_ORB_PACKET:
        return "SpawnExperienceOrb";
    case CLIENTBOUND_MAP_ITEM_DATA:
        return "ClientboundMapItemData";
    case MAP_INFO_REQUEST_PACKET:
        return "MapInfoRequest";
    case REQUEST_CHUNK_RADIUS_PACKET:
        return "RequestChunkRadius";
    case CHUNK_RADIUS_UPDATED_PACKET:
        return "ChunkRadiusUpdated";
    case ITEM_FRAME_DROP_ITEM_PACKET:
        return "ItemFrameDropItem";
    case REPLACE_ITEM_IN_SLOT_PACKET:
        return "ReplaceItemInSlot";
    case GAME_RULES_CHANGED_PACKET:
        return "GameRulesChanged";
    case CAMERA_PACKET:
        return "Camera";
    case ADD_ITEM_PACKET:
        return "AddItem";
    case BOSS_EVENT_PACKET:
        return "BossEvent";
    case SHOW_CREDITS_PACKET:
        return "ShowCredits";
    case AVAILABLE_COMMANDS_PACKET:
        return "AvailableCommands";
    case COMMAND_STEP_PACKET:
        return "CommandStep";
    case COMMAND_BLOCK_UPDATE_PACKET:
        return "CommandBlockUpdate";
    case UPDATE_TRADE_PACKET:
        return "UpdateTrade";
    case UPDATE_EQUIP_PACKET:
        return "UpdateEquip";
    case RESOURCE_PACK_DATA_INFO_PACKET:
        return "ResourcePackDataInfo";
    case RESOURCE_PACK_CHUNK_DATA_PACKET:
        return "ResourcePackChunkData";
    case RESOURCE_PACK_CHUNK_REQUEST_PACKET:
        return "ResourcePackChunkRequest";
    case TRANSFER_PACKET:
        return "Transfer";
    case PLAY_SOUND_PACKET:
        return "PlaySound";
    case STOP_SOUND_PACKET:
        return "StopSound";
    case SET_TITLE_PACKET:
        return "SetTitle";
    default:
        return "UNKNOWN";
    }
}

} // namespace cursestone::network::protocol
