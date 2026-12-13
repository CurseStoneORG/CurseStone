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
// PacketPool.cpp — instantiate the right DataPacket subclass by ID.
//
// This is the central switch that mirrors Player::handleDataPacket's
// switch over NETWORK_ID constants. Each case instantiates a fresh packet
// of the requested type; the caller (Network::dispatchSingle) is then
// responsible for invoking decode() and dispatching to the Player.
#include "PacketPool.h"

// Include every concrete packet type the server understands.
#include "LoginPacket.h"
#include "PlayStatusPacket.h"
#include "DisconnectPacket.h"
#include "BatchPacket.h"
#include "TextPacket.h"
#include "SetTimePacket.h"
#include "StartGamePacket.h"
#include "PlaySoundPacket.h"
#include "SetTitlePacket.h"
#include "AddPlayerPacket.h"
#include "RemoveEntityPacket.h"
#include "MoveEntityPacket.h"
#include "MovePlayerPacket.h"
#include "FullChunkDataPacket.h"
#include "SetSpawnPositionPacket.h"
#include "SetHealthPacket.h"
#include "SetDifficultyPacket.h"
#include "AdventureSettingsPacket.h"
#include "PlayerListPacket.h"
#include "RequestChunkRadiusPacket.h"
#include "ChunkRadiusUpdatedPacket.h"
#include "PlayerActionPacket.h"
#include "UseItemPacket.h"
#include "RemoveBlockPacket.h"
#include "UpdateBlockPacket.h"
#include "LevelEventPacket.h"
#include "AnimatePacket.h"
#include "MobEquipmentPacket.h"
#include "MobArmorEquipmentPacket.h"
#include "AddItemEntityPacket.h"
#include "EntityEventPacket.h"
#include "InteractPacket.h"
#include "DropItemPacket.h"
#include "ContainerOpenPacket.h"
#include "ContainerClosePacket.h"
#include "ContainerSetContentPacket.h"
#include "ContainerSetSlotPacket.h"
#include "CraftingEventPacket.h"
#include "BlockEntityDataPacket.h"
#include "ItemFrameDropItemPacket.h"
#include "ResourcePacksInfoPacket.h"
#include "ResourcePackStackPacket.h"
#include "ResourcePackClientResponsePacket.h"
#include "LevelSoundEventPacket.h"
#include "AvailableCommandsPacket.h"
#include "CommandStepPacket.h"
#include "BossEventPacket.h"
#include "StopSoundPacket.h"
#include "TransferPacket.h"
#include "SetCommandsEnabledPacket.h"
#include "ShowCreditsPacket.h"
#include "RiderJumpPacket.h"
#include "CameraPacket.h"
#include "ClientToServerHandshakePacket.h"
#include "ServerToClientHandshakePacket.h"
#include "AddHangingEntityPacket.h"
#include "AddPaintingPacket.h"
#include "AddItemPacket.h"
#include "EntityFallPacket.h"
#include "HurtArmorPacket.h"
#include "SetEntityLinkPacket.h"
#include "SpawnExperienceOrbPacket.h"
#include "GameRulesChangedPacket.h"
#include "EventPacket.h"
#include "BlockPickRequestPacket.h"
#include "InventoryActionPacket.h"
#include "MapInfoRequestPacket.h"
#include "PlayerInputPacket.h"
#include "ReplaceItemInSlotPacket.h"
#include "CommandBlockUpdatePacket.h"
#include "ClientboundMapItemDataPacket.h"
#include "ResourcePackChunkDataPacket.h"
#include "ResourcePackChunkRequestPacket.h"
#include "ResourcePackDataInfoPacket.h"
#include "UpdateEquipPacket.h"
#include "UpdateTradePacket.h"

namespace cursestone::network::protocol {

std::unique_ptr<DataPacket> PacketPool::create(uint8_t pid) const {
    switch (pid) {
    case LOGIN_PACKET:
        return std::make_unique<LoginPacket>();
    case PLAY_STATUS_PACKET:
        return std::make_unique<PlayStatusPacket>();
    case DISCONNECT_PACKET:
        return std::make_unique<DisconnectPacket>();
    case BATCH_PACKET:
        return std::make_unique<BatchPacket>();
    case TEXT_PACKET:
        return std::make_unique<TextPacket>();
    case SET_TIME_PACKET:
        return std::make_unique<SetTimePacket>();
    case START_GAME_PACKET:
        return std::make_unique<StartGamePacket>();
    case ADD_PLAYER_PACKET:
        return std::make_unique<AddPlayerPacket>();
    case REMOVE_ENTITY_PACKET:
        return std::make_unique<RemoveEntityPacket>();
    case MOVE_ENTITY_PACKET:
        return std::make_unique<MoveEntityPacket>();
    case MOVE_PLAYER_PACKET:
        return std::make_unique<MovePlayerPacket>();
    case FULL_CHUNK_DATA_PACKET:
        return std::make_unique<FullChunkDataPacket>();
    case SET_SPAWN_POSITION_PACKET:
        return std::make_unique<SetSpawnPositionPacket>();
    case SET_HEALTH_PACKET:
        return std::make_unique<SetHealthPacket>();
    case SET_DIFFICULTY_PACKET:
        return std::make_unique<SetDifficultyPacket>();
    case ADVENTURE_SETTINGS_PACKET:
        return std::make_unique<AdventureSettingsPacket>();
    case PLAYER_LIST_PACKET:
        return std::make_unique<PlayerListPacket>();
    case REQUEST_CHUNK_RADIUS_PACKET:
        return std::make_unique<RequestChunkRadiusPacket>();
    case CHUNK_RADIUS_UPDATED_PACKET:
        return std::make_unique<ChunkRadiusUpdatedPacket>();
    case PLAYER_ACTION_PACKET:
        return std::make_unique<PlayerActionPacket>();
    case USE_ITEM_PACKET:
        return std::make_unique<UseItemPacket>();
    case REMOVE_BLOCK_PACKET:
        return std::make_unique<RemoveBlockPacket>();
    case UPDATE_BLOCK_PACKET:
        return std::make_unique<UpdateBlockPacket>();
    case LEVEL_EVENT_PACKET:
        return std::make_unique<LevelEventPacket>();
    case ANIMATE_PACKET:
        return std::make_unique<AnimatePacket>();
    case MOB_EQUIPMENT_PACKET:
        return std::make_unique<MobEquipmentPacket>();
    case MOB_ARMOR_EQUIPMENT_PACKET:
        return std::make_unique<MobArmorEquipmentPacket>();
    case ADD_ITEM_ENTITY_PACKET:
        return std::make_unique<AddItemEntityPacket>();
    case ENTITY_EVENT_PACKET:
        return std::make_unique<EntityEventPacket>();
    case INTERACT_PACKET:
        return std::make_unique<InteractPacket>();
    // The client→server set below mirrors the 1.1.x reference server's
    // Player::handleDataPacket dispatch. Without a case, a legitimate
    // client packet was discarded as an unknown id and the session state
    // desynchronized.
    case DROP_ITEM_PACKET:
        return std::make_unique<DropItemPacket>();
    case CONTAINER_OPEN_PACKET:
        return std::make_unique<ContainerOpenPacket>();
    case CONTAINER_CLOSE_PACKET:
        return std::make_unique<ContainerClosePacket>();
    case CONTAINER_SET_CONTENT_PACKET:
        return std::make_unique<ContainerSetContentPacket>();
    case CONTAINER_SET_SLOT_PACKET:
        return std::make_unique<ContainerSetSlotPacket>();
    case CRAFTING_EVENT_PACKET:
        return std::make_unique<CraftingEventPacket>();
    case BLOCK_ENTITY_DATA_PACKET:
        return std::make_unique<BlockEntityDataPacket>();
    case ITEM_FRAME_DROP_ITEM_PACKET:
        return std::make_unique<ItemFrameDropItemPacket>();
    case RESOURCE_PACKS_INFO_PACKET:
        return std::make_unique<ResourcePacksInfoPacket>();
    case RESOURCE_PACK_STACK_PACKET:
        return std::make_unique<ResourcePackStackPacket>();
    case RESOURCE_PACK_CLIENT_RESPONSE_PACKET:
        return std::make_unique<ResourcePackClientResponsePacket>();
    case LEVEL_SOUND_EVENT_PACKET:
        return std::make_unique<LevelSoundEventPacket>();
    case AVAILABLE_COMMANDS_PACKET:
        return std::make_unique<AvailableCommandsPacket>();
    case COMMAND_STEP_PACKET:
        return std::make_unique<CommandStepPacket>();
    case PLAY_SOUND_PACKET:
        return std::make_unique<PlaySoundPacket>();
    case SET_TITLE_PACKET:
        return std::make_unique<SetTitlePacket>();
    // The 1.1.x registry: every packet id the era reference registers, so
    // a legitimate client body never lands in the unknown-id discard path
    // (a skipped id on the reliable channel desynchronized the session).
    case SERVER_TO_CLIENT_HANDSHAKE:
        return std::make_unique<ServerToClientHandshakePacket>();
    case CLIENT_TO_SERVER_HANDSHAKE:
        return std::make_unique<ClientToServerHandshakePacket>();
    case ADD_HANGING_ENTITY_PACKET:
        return std::make_unique<AddHangingEntityPacket>();
    case ADD_PAINTING_PACKET:
        return std::make_unique<AddPaintingPacket>();
    case RIDER_JUMP_PACKET:
        return std::make_unique<RiderJumpPacket>();
    case ENTITY_FALL_PACKET:
        return std::make_unique<EntityFallPacket>();
    case HURT_ARMOR_PACKET:
        return std::make_unique<HurtArmorPacket>();
    case BLOCK_PICK_REQUEST_PACKET:
        return std::make_unique<BlockPickRequestPacket>();
    case SET_ENTITY_LINK_PACKET:
        return std::make_unique<SetEntityLinkPacket>();
    case PLAYER_INPUT_PACKET:
        return std::make_unique<PlayerInputPacket>();
    case SET_COMMANDS_ENABLED_PACKET:
        return std::make_unique<SetCommandsEnabledPacket>();
    case INVENTORY_ACTION_PACKET:
        return std::make_unique<InventoryActionPacket>();
    case EVENT_PACKET:
        return std::make_unique<EventPacket>();
    case SPAWN_EXPERIENCE_ORB_PACKET:
        return std::make_unique<SpawnExperienceOrbPacket>();
    case CLIENTBOUND_MAP_ITEM_DATA:
        return std::make_unique<ClientboundMapItemDataPacket>();
    case MAP_INFO_REQUEST_PACKET:
        return std::make_unique<MapInfoRequestPacket>();
    case GAME_RULES_CHANGED_PACKET:
        return std::make_unique<GameRulesChangedPacket>();
    case CAMERA_PACKET:
        return std::make_unique<CameraPacket>();
    case ADD_ITEM_PACKET:
        return std::make_unique<AddItemPacket>();
    case BOSS_EVENT_PACKET:
        return std::make_unique<BossEventPacket>();
    case SHOW_CREDITS_PACKET:
        return std::make_unique<ShowCreditsPacket>();
    case COMMAND_BLOCK_UPDATE_PACKET:
        return std::make_unique<CommandBlockUpdatePacket>();
    case UPDATE_TRADE_PACKET:
        return std::make_unique<UpdateTradePacket>();
    case UPDATE_EQUIP_PACKET:
        return std::make_unique<UpdateEquipPacket>();
    case RESOURCE_PACK_CHUNK_DATA_PACKET:
        return std::make_unique<ResourcePackChunkDataPacket>();
    case RESOURCE_PACK_CHUNK_REQUEST_PACKET:
        return std::make_unique<ResourcePackChunkRequestPacket>();
    case RESOURCE_PACK_DATA_INFO_PACKET:
        return std::make_unique<ResourcePackDataInfoPacket>();
    case TRANSFER_PACKET:
        return std::make_unique<TransferPacket>();
    case STOP_SOUND_PACKET:
        return std::make_unique<StopSoundPacket>();
    default:
        // Unknown packet — return nullptr so callers can log + skip.
        return nullptr;
    }
}

} // namespace cursestone::network::protocol
