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
#include "ResourcePackStackPacket.h"

namespace cursestone::network::protocol {

void ResourcePackStackPacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeU8(mustAccept ? 1 : 0);
    w.writeVarU32((uint32_t)behaviorPackStack.size());
    for (const auto& e : behaviorPackStack) {
        w.writeString(e.packId);
        w.writeString(e.version);
    }
    w.writeVarU32((uint32_t)resourcePackStack.size());
    for (const auto& e : resourcePackStack) {
        w.writeString(e.packId);
        w.writeString(e.version);
    }
}

bool ResourcePackStackPacket::decode(const uint8_t* data, size_t len) {
    // Serverbound-only on this server.
    (void)data;
    (void)len;
    return false;
}

} // namespace cursestone::network::protocol
