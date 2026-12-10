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
// AddPaintingPacket.h — clientbound. Spawns a painting body: block
// position of the surface it hangs on, the facing direction and the
// painting's motive name the client's resource table resolves.
//
// Wire format (MCPE 1.1.x, id 0x17):
//   [1 byte ID 0x17]
//   [VarInt]              eid (unique and runtime id in one value)
//   [VarInt x2 + UVarInt] block position x, z (signed) and y (unsigned)
//   [VarInt]              direction
//   [String]              title (motive name)
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <string>
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API AddPaintingPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return ADD_PAINTING_PACKET;
    }

    int64_t eid = 0;
    int32_t x = 0, y = 0, z = 0;
    int32_t direction = 0;
    std::string title;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
