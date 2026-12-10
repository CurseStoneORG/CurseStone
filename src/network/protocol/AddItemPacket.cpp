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
// AddItemPacket.cpp — encode/decode. The slot record is the shared 1.1.x
// encoding (writeItemSlot): id 0 serializes as a single zero varint.
#include "AddItemPacket.h"

namespace cursestone::network::protocol {

void AddItemPacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeItemSlot(itemId, itemDamage, itemCount, itemNbt);
}

bool AddItemPacket::decode(const uint8_t* data, size_t len) {
    PacketReader r(data, len);
    uint16_t id = 0, damage = 0;
    int count = 0;
    std::string nbt;
    if (!r.readItemSlot(id, damage, count, nbt))
        return false;
    itemId = id;
    itemDamage = damage;
    itemCount = count;
    itemNbt = std::move(nbt);
    return true;
}

} // namespace cursestone::network::protocol
