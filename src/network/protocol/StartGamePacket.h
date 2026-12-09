/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| \__/\ |_| | |  \__ \  __/\__/ / || (_) | | | |  __/
 \____/\__,_|_|  |___/\___\____/ \__\___/|_| |_|\___|

 * CurseStone | Open Source server Software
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
// StartGamePacket.h — server tells client "world starts now".
//
// Wire format (MCPE 1.1.x, id 0x0b) — little-endian + varints:
//   [1 byte ID 0x0b]
//   [Zigzag VarI64] entityUniqueId  (the player's entity id)
//   [Zigzag VarI64] entityRuntimeId (same value as entityUniqueId)
//   [Zigzag VarInt] playerGamemode  (0=survival, 1=creative, 2=adventure)
//   [Float32 LE   ] x, y, z         (player start position)
//   [Float32 LE   ] pitch
//   [Float32 LE   ] yaw
//   [Zigzag VarInt] seed
//   [Zigzag VarInt] dimension       (0=Overworld, 1=Nether, 2=End)
//   [Zigzag VarInt] generator       (0=old, 1=infinite, 2=flat)
//   [Zigzag VarInt] worldGamemode
//   [Zigzag VarInt] difficulty
//   [BlockCoords   ] spawnX, spawnY, spawnZ (zigzag x, unsigned y, zigzag z)
//   [Uint8        ] hasAchievementsDisabled
//   [Zigzag VarInt] dayCycleStopTime (-1 = cycle running)
//   [Uint8        ] eduMode
//   [Float32 LE   ] rainLevel
//   [Float32 LE   ] lightningLevel
//   [Uint8        ] commandsEnabled
//   [Uint8        ] isTexturePacksRequired
//   [VarUInt      ] game rule count (2), then per rule:
//       [String] name, [VarUInt] type (1=bool), [Uint8] value
//   [String       ] levelId
//   [String       ] worldName
//   [String       ] premiumWorldTemplateId
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <vector>
#include <cstdint>
#include <string>

namespace cursestone::network::protocol {

class CS_API StartGamePacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return START_GAME_PACKET;
    }

    int64_t entityUniqueId = 0;
    int64_t entityRuntimeId = 0;
    int playerGamemode = 0;
    float x = 0.0f;
    float y = 64.0f;
    float z = 0.0f;
    float pitch = 0.0f;
    float yaw = 0.0f;
    int32_t seed = 0;
    int dimension = 0; // 0=Overworld, 1=Nether, 2=End
    int generator = 1; // 1 = infinite
    int worldGamemode = 0;
    int difficulty = 1;
    int32_t spawnX = 0;
    int32_t spawnY = 64;
    int32_t spawnZ = 0;
    bool hasAchievementsDisabled = true;
    int32_t dayCycleStopTime = -1;
    bool eduMode = false;
    float rainLevel = 0.0f;
    float lightningLevel = 0.0f;
    bool commandsEnabled = true;
    bool isTexturePacksRequired = true;
    std::string levelId;
    std::string worldName;
    std::string premiumWorldTemplateId;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
