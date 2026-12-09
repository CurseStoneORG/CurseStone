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
// MobEquipmentPacket.cpp — decode/encode.
//
// Protocol 113 field order: zigzag varint eid, item slot (writeItemSlot),
// then the hotbarSlot / selectedSlot / windowId bytes.
#include "MobEquipmentPacket.h"

namespace cursestone::network::protocol {

void MobEquipmentPacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeVarI64(eid);
    w.writeItemSlot((uint16_t)itemId, (uint16_t)itemDamage, itemCount, itemNbt);
    w.writeU8(hotbarSlot);
    w.writeU8(selectedSlot);
    w.writeU8((uint8_t)windowId);
}

bool MobEquipmentPacket::decode(const uint8_t* data, size_t len) {
    PacketReader r(data, len);
    if (!r.readVarI64(eid))
        return false;
    uint16_t id = 0, damage = 0;
    int count = 0;
    if (!r.readItemSlot(id, damage, count, itemNbt))
        return false;
    itemId = (int16_t)id;
    itemDamage = (int16_t)damage;
    itemCount = (uint8_t)count;
    if (!r.readU8(hotbarSlot))
        return false;
    if (!r.readU8(selectedSlot))
        return false;
    uint8_t window = 0;
    if (!r.readU8(window))
        return false;
    windowId = window;
    return true;
}

} // namespace cursestone::network::protocol
