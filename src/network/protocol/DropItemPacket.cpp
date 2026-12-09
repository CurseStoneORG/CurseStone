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
// DropItemPacket implementation (client→server).
// 1.1.x: type byte, then the item stack via readItemSlot. The server
// never sends this packet, so encode() stays empty.
#include "DropItemPacket.h"

namespace cursestone::network::protocol {

void DropItemPacket::encode(std::vector<uint8_t>& out) const {
    (void)out;
}

bool DropItemPacket::decode(const uint8_t* buf, size_t len) {
    PacketReader r(buf, len);
    if (!r.readU8(type))
        return false;
    uint16_t id = 0;
    uint16_t damage = 0;
    int count = 0;
    std::string nbt; // dropped item's NBT blob — decoded, not consumed
    if (!r.readItemSlot(id, damage, count, nbt))
        return false;
    itemId = (int16_t)id;
    itemDamage = (int16_t)damage;
    itemCount = (uint8_t)(count & 0xff);
    return true;
}

} // namespace cursestone::network::protocol
