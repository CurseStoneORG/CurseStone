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
// FullChunkDataPacket.cpp — encode/decode.
//
// 1.1.x: chunk coords as zigzag varints and the chunk payload as a
// varint-prefixed string (no order byte).
#include "FullChunkDataPacket.h"

namespace cursestone::network::protocol {

void FullChunkDataPacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeVarI32(chunkX);
    w.writeVarI32(chunkZ);
    w.writeString(std::string(data.begin(), data.end()));
}

bool FullChunkDataPacket::decode(const uint8_t* buf, size_t len) {
    PacketReader r(buf, len);
    if (!r.readVarI32(chunkX))
        return false;
    if (!r.readVarI32(chunkZ))
        return false;
    std::string payload;
    if (!r.readString(payload))
        return false;
    data.assign(payload.begin(), payload.end());
    return true;
}

} // namespace cursestone::network::protocol
