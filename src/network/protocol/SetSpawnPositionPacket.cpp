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
// SetSpawnPositionPacket.cpp — encode/decode.
// 1.1.x: spawnType varint, block coords as (zigzag x, unsigned y,
// zigzag z) via writeBlockCoords, then the forced flag byte.
#include "SetSpawnPositionPacket.h"

namespace cursestone::network::protocol {

void SetSpawnPositionPacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeVarI32(spawnType);
    w.writeBlockCoords(x, y, z);
    w.writeU8(spawnForced ? 1 : 0);
}

bool SetSpawnPositionPacket::decode(const uint8_t* data, size_t len) {
    PacketReader r(data, len);
    if (!r.readVarI32(spawnType))
        return false;
    if (!r.readBlockCoords(x, y, z))
        return false;
    uint8_t forced = 0;
    if (!r.readU8(forced))
        return false;
    spawnForced = (forced != 0);
    return true;
}

} // namespace cursestone::network::protocol
