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
// Info.h — MCPE 1.1.x packet IDs (protocol 110-113, current 113: 0x01 - 0x5d).
// The batch envelope travels outside the table as 0xfe.
// Mirrors network/mcpe/protocol/ProtocolInfo of the 1.1.x reference servers.
#pragma once

#include <cstdint>

namespace cursestone::network::protocol {

constexpr int CURRENT_PROTOCOL = 113;

// Client releases sharing this protocol family. 1.1.0-1.1.2 clients report
// 110-112; every 1.1.3+ client reports 113. The wire format is shared.
constexpr int PROTOCOL_V1_1_0 = 110;
constexpr int PROTOCOL_V1_1_1 = 111;
constexpr int PROTOCOL_V1_1_2 = 112;
constexpr int PROTOCOL_V1_1_3 = 113;
constexpr int ACCEPTED_PROTOCOLS[4] = {110, 111, 112, 113};

inline bool isAcceptedProtocol(int protocol) {
    return protocol == ACCEPTED_PROTOCOLS[0] || protocol == ACCEPTED_PROTOCOLS[1] ||
           protocol == ACCEPTED_PROTOCOLS[2] || protocol == ACCEPTED_PROTOCOLS[3];
}

constexpr const char* MINECRAFT_VERSION_NETWORK = "1.1.7";

// Packet ID constants. Names follow the reference server's packet naming convention.
constexpr uint8_t LOGIN_PACKET = 0x01;
constexpr uint8_t PLAY_STATUS_PACKET = 0x02;
constexpr uint8_t SERVER_TO_CLIENT_HANDSHAKE = 0x03;
constexpr uint8_t CLIENT_TO_SERVER_HANDSHAKE = 0x04;
constexpr uint8_t DISCONNECT_PACKET = 0x05;
constexpr uint8_t RESOURCE_PACKS_INFO_PACKET = 0x06;
constexpr uint8_t RESOURCE_PACK_STACK_PACKET = 0x07;
constexpr uint8_t RESOURCE_PACK_CLIENT_RESPONSE_PACKET = 0x08;
constexpr uint8_t TEXT_PACKET = 0x09;
constexpr uint8_t SET_TIME_PACKET = 0x0a;
constexpr uint8_t START_GAME_PACKET = 0x0b;
constexpr uint8_t ADD_PLAYER_PACKET = 0x0c;
constexpr uint8_t ADD_ENTITY_PACKET = 0x0d;
constexpr uint8_t REMOVE_ENTITY_PACKET = 0x0e;
constexpr uint8_t ADD_ITEM_ENTITY_PACKET = 0x0f;
constexpr uint8_t ADD_HANGING_ENTITY_PACKET = 0x10;
constexpr uint8_t TAKE_ITEM_ENTITY_PACKET = 0x11;
constexpr uint8_t MOVE_ENTITY_PACKET = 0x12;
constexpr uint8_t MOVE_PLAYER_PACKET = 0x13;
constexpr uint8_t RIDER_JUMP_PACKET = 0x14;
constexpr uint8_t REMOVE_BLOCK_PACKET = 0x15;
constexpr uint8_t UPDATE_BLOCK_PACKET = 0x16;
constexpr uint8_t ADD_PAINTING_PACKET = 0x17;
constexpr uint8_t EXPLODE_PACKET = 0x18;
constexpr uint8_t LEVEL_SOUND_EVENT_PACKET = 0x19;
constexpr uint8_t LEVEL_EVENT_PACKET = 0x1a;
constexpr uint8_t BLOCK_EVENT_PACKET = 0x1b;
constexpr uint8_t ENTITY_EVENT_PACKET = 0x1c;
constexpr uint8_t MOB_EFFECT_PACKET = 0x1d;
constexpr uint8_t UPDATE_ATTRIBUTES_PACKET = 0x1e;
constexpr uint8_t MOB_EQUIPMENT_PACKET = 0x1f;
constexpr uint8_t MOB_ARMOR_EQUIPMENT_PACKET = 0x20;
constexpr uint8_t INTERACT_PACKET = 0x21;
constexpr uint8_t BLOCK_PICK_REQUEST_PACKET = 0x22;
constexpr uint8_t USE_ITEM_PACKET = 0x23;
constexpr uint8_t PLAYER_ACTION_PACKET = 0x24;
constexpr uint8_t ENTITY_FALL_PACKET = 0x25;
constexpr uint8_t HURT_ARMOR_PACKET = 0x26;
constexpr uint8_t SET_ENTITY_DATA_PACKET = 0x27;
constexpr uint8_t SET_ENTITY_MOTION_PACKET = 0x28;
constexpr uint8_t SET_ENTITY_LINK_PACKET = 0x29;
constexpr uint8_t SET_HEALTH_PACKET = 0x2a;
constexpr uint8_t SET_SPAWN_POSITION_PACKET = 0x2b;
constexpr uint8_t ANIMATE_PACKET = 0x2c;
constexpr uint8_t RESPAWN_PACKET = 0x2d;
constexpr uint8_t DROP_ITEM_PACKET = 0x2e;
constexpr uint8_t INVENTORY_ACTION_PACKET = 0x2f;
constexpr uint8_t CONTAINER_OPEN_PACKET = 0x30;
constexpr uint8_t CONTAINER_CLOSE_PACKET = 0x31;
constexpr uint8_t CONTAINER_SET_SLOT_PACKET = 0x32;
constexpr uint8_t CONTAINER_SET_DATA_PACKET = 0x33;
constexpr uint8_t CONTAINER_SET_CONTENT_PACKET = 0x34;
constexpr uint8_t CRAFTING_DATA_PACKET = 0x35;
constexpr uint8_t CRAFTING_EVENT_PACKET = 0x36;
constexpr uint8_t ADVENTURE_SETTINGS_PACKET = 0x37;
constexpr uint8_t BLOCK_ENTITY_DATA_PACKET = 0x38;
constexpr uint8_t PLAYER_INPUT_PACKET = 0x39;
constexpr uint8_t FULL_CHUNK_DATA_PACKET = 0x3a;
constexpr uint8_t SET_COMMANDS_ENABLED_PACKET = 0x3b;
constexpr uint8_t SET_DIFFICULTY_PACKET = 0x3c;
constexpr uint8_t CHANGE_DIMENSION_PACKET = 0x3d;
constexpr uint8_t SET_PLAYER_GAMETYPE_PACKET = 0x3e;
constexpr uint8_t PLAYER_LIST_PACKET = 0x3f;
constexpr uint8_t SIMPLE_EVENT_PACKET = 0x40;
constexpr uint8_t EVENT_PACKET = 0x41;
constexpr uint8_t SPAWN_EXPERIENCE_ORB_PACKET = 0x42;
constexpr uint8_t CLIENTBOUND_MAP_ITEM_DATA = 0x43;
constexpr uint8_t MAP_INFO_REQUEST_PACKET = 0x44;
constexpr uint8_t REQUEST_CHUNK_RADIUS_PACKET = 0x45;
constexpr uint8_t CHUNK_RADIUS_UPDATED_PACKET = 0x46;
constexpr uint8_t ITEM_FRAME_DROP_ITEM_PACKET = 0x47;
constexpr uint8_t REPLACE_ITEM_IN_SLOT_PACKET = 0x48;
constexpr uint8_t GAME_RULES_CHANGED_PACKET = 0x49;
constexpr uint8_t CAMERA_PACKET = 0x4a;
constexpr uint8_t ADD_ITEM_PACKET = 0x4b;
constexpr uint8_t BOSS_EVENT_PACKET = 0x4c;
constexpr uint8_t SHOW_CREDITS_PACKET = 0x4d;
constexpr uint8_t AVAILABLE_COMMANDS_PACKET = 0x4e;
constexpr uint8_t COMMAND_STEP_PACKET = 0x4f;
constexpr uint8_t COMMAND_BLOCK_UPDATE_PACKET = 0x50;
constexpr uint8_t UPDATE_TRADE_PACKET = 0x51;
constexpr uint8_t UPDATE_EQUIP_PACKET = 0x52;
constexpr uint8_t RESOURCE_PACK_DATA_INFO_PACKET = 0x53;
constexpr uint8_t RESOURCE_PACK_CHUNK_DATA_PACKET = 0x54;
constexpr uint8_t RESOURCE_PACK_CHUNK_REQUEST_PACKET = 0x55;
constexpr uint8_t TRANSFER_PACKET = 0x56;
constexpr uint8_t PLAY_SOUND_PACKET = 0x57;
constexpr uint8_t STOP_SOUND_PACKET = 0x58;
constexpr uint8_t SET_TITLE_PACKET = 0x59;
constexpr uint8_t ADD_BEHAVIOR_TREE_PACKET = 0x5a;
constexpr uint8_t STRUCTURE_BLOCK_UPDATE_PACKET = 0x5b;
constexpr uint8_t SHOW_STORE_OFFER_PACKET = 0x5c;
constexpr uint8_t PURCHASE_RECEIPT_PACKET = 0x5d;

// The zlib batch envelope. 0x06 was the batch id on protocol 84; on the 1.1.x
// table that slot belongs to ResourcePacksInfo and the batch moved outside
// the game packet range.
constexpr uint8_t BATCH_PACKET = 0xfe;

} // namespace cursestone::network::protocol
