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
// SetSpawnPositionPacket.h — sync the player's spawn point.
//
// Wire format (MCPE 1.1.x, id 0x2b):
//   [1 byte ID 0x2b]
//   [Zigzag VarInt] spawnType (0 = player spawn, 1 = world spawn)
//   [BlockCoords   ] x, y, z  (zigzag x, unsigned y, zigzag z)
//   [Uint8        ] spawnForced (1 = client may not move the spawn)
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <vector>
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API SetSpawnPositionPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return SET_SPAWN_POSITION_PACKET;
    }

    static constexpr int TYPE_PLAYER_SPAWN = 0;
    static constexpr int TYPE_WORLD_SPAWN = 1;

    int spawnType = 0; // 0 = player spawn, 1 = world spawn
    int32_t x = 0;
    int32_t y = 64;
    int32_t z = 0;
    bool spawnForced = false;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
