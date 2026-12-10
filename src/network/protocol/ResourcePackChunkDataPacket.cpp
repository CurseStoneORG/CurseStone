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
// ResourcePackChunkDataPacket.cpp — encode/decode.
#include "ResourcePackChunkDataPacket.h"

namespace cursestone::network::protocol {

void ResourcePackChunkDataPacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeString(packId);
    w.writeU32LE(chunkIndex);
    w.writeU64LE((uint64_t)progress);
    w.writeU32LE((uint32_t)data.size());
    w.writeBytes(data.data(), data.size());
}

bool ResourcePackChunkDataPacket::decode(const uint8_t* body, size_t len) {
    PacketReader r(body, len);
    if (!r.readString(packId))
        return false;
    if (!r.readU32LE(chunkIndex))
        return false;
    uint64_t offset = 0;
    if (!r.readU64LE(offset))
        return false;
    progress = (int64_t)offset;
    uint32_t size = 0;
    if (!r.readU32LE(size))
        return false;
    if (size > r.remaining())
        return false;
    data.resize(size);
    return r.readBytes(data.data(), size);
}

} // namespace cursestone::network::protocol
