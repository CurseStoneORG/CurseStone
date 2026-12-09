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
#include "ResourcePackClientResponsePacket.h"

namespace cursestone::network::protocol {

void ResourcePackClientResponsePacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeU8(status);
    w.writeU16LE((uint16_t)packEntries.size());
    for (const auto& id : packEntries)
        w.writeString(id);
}

bool ResourcePackClientResponsePacket::decode(const uint8_t* data, size_t len) {
    PacketReader r(data, len);
    uint8_t st = 0;
    if (!r.readU8(st))
        return false;
    status = st;
    uint16_t count = 0;
    if (!r.readU16LE(count))
        return false;
    packEntries.clear();
    packEntries.reserve(count);
    for (uint16_t i = 0; i < count; ++i) {
        std::string id;
        if (!r.readString(id))
            return false;
        packEntries.push_back(std::move(id));
    }
    return true;
}

} // namespace cursestone::network::protocol
