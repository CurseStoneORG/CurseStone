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
#include "ResourcePacksInfoPacket.h"

namespace cursestone::network::protocol {

static void encodeEntry(std::vector<uint8_t>& out, const ResourcePacksInfoPacket::Entry& e) {
    PacketWriter w(out);
    w.writeString(e.packId);
    w.writeString(e.version);
    w.writeU64LE((uint64_t)e.sizeBytes);
    w.writeString(e.encryptionKey);
}

void ResourcePacksInfoPacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeU8(mustAccept ? 1 : 0);
    w.writeU16LE((uint16_t)behaviorPackEntries.size());
    for (const auto& e : behaviorPackEntries)
        encodeEntry(out, e);
    w.writeU16LE((uint16_t)resourcePackEntries.size());
    for (const auto& e : resourcePackEntries)
        encodeEntry(out, e);
}

bool ResourcePacksInfoPacket::decode(const uint8_t* data, size_t len) {
    // Serverbound-only on this server: the client never sends pack info.
    (void)data;
    (void)len;
    return false;
}

} // namespace cursestone::network::protocol
