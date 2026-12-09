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
// UpdateBlockPacket.cpp — encode/decode.
//
// 1.1.x: block coords via writeBlockCoords, then two unsigned varints:
// blockId and the packed (flags << 4) | blockData byte — flags in the
// HIGH nibble, block data in the LOW nibble, same packing as protocol 84.
#include "UpdateBlockPacket.h"

namespace cursestone::network::protocol {

void UpdateBlockPacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeBlockCoords(x, y, z);
    w.writeVarU32(blockId);
    w.writeVarU32((uint32_t)(((flags & 0x0F) << 4) | (blockData & 0x0F)));
}

bool UpdateBlockPacket::decode(const uint8_t* data, size_t len) {
    PacketReader r(data, len);
    uint32_t id = 0;
    uint32_t combined = 0;
    int32_t ry = 0;
    if (!r.readBlockCoords(x, ry, z))
        return false;
    y = (uint8_t)ry;
    if (!r.readVarU32(id))
        return false;
    blockId = (uint8_t)id;
    if (!r.readVarU32(combined))
        return false;
    flags = (uint8_t)(combined >> 4);
    blockData = (uint8_t)(combined & 0x0F);
    return true;
}

} // namespace cursestone::network::protocol