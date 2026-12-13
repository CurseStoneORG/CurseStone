/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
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
#include "ResourcePackDataInfoPacket.h"

namespace cursestone::network::protocol {

void ResourcePackDataInfoPacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);

    w.writeString(packId);
    w.writeU32LE(maxChunkSize);
    w.writeU32LE(chunkCount);
    w.writeU64LE(compressedPackSize);
    w.writeString(sha256);
}

bool ResourcePackDataInfoPacket::decode(const uint8_t* data, size_t len) {
    // Serverbound-only on this server: the client never sends pack info.
    (void)data;
    (void)len;
    return false;
}

} // namespace cursestone::network::protocol
