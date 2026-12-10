/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| \__/\ |_| | |  \__ \  __/ _ \`--. \ __/ _ \| '_ \ / _ \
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
// SpawnExperienceOrbPacket.h — clientbound. Spawns one floating
// experience orb at a world position carrying @p amount experience
// points; the client sizes the orb sprite from the value.
//
// Wire format (MCPE 1.1.x, id 0x42):
//   [1 byte ID 0x42]
//   [Float32 LE x3] position x, y, z
//   [VarInt]        amount
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API SpawnExperienceOrbPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return SPAWN_EXPERIENCE_ORB_PACKET;
    }

    float x = 0, y = 0, z = 0;
    int32_t amount = 0;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
