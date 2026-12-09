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
// ContainerSetSlotPacket.cpp — encode/decode.
//
// 1.1.x body: windowid byte, slot + hotbarSlot zigzag varints, the item
// slot (writeItemSlot/readItemSlot) and the trailing selectSlot byte.
// The slot carries an optional raw NBT blob — a custom-named item needs
// it so the client keeps showing the name after the server confirms a
// slot change.
#include "ContainerSetSlotPacket.h"

namespace cursestone::network::protocol {

void ContainerSetSlotPacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeU8(windowid);
    w.writeVarI32(slot);
    w.writeVarI32(hotbarSlot);
    w.writeItemSlot(static_cast<uint16_t>(itemId), static_cast<uint16_t>(itemDamage),
                    itemCount, itemNbt);
    w.writeU8(static_cast<uint8_t>(selectSlot));
}

bool ContainerSetSlotPacket::decode(const uint8_t* buf, size_t len) {
    PacketReader r(buf, len);
    if (!r.readU8(windowid))
        return false;
    int32_t slotVal = 0;
    if (!r.readVarI32(slotVal))
        return false;
    slot = (int16_t)slotVal;
    int32_t hotbarVal = 0;
    if (!r.readVarI32(hotbarVal))
        return false;
    hotbarSlot = (int16_t)hotbarVal;
    uint16_t id = 0;
    uint16_t damage = 0;
    int count = 0;
    if (!r.readItemSlot(id, damage, count, itemNbt))
        return false;
    itemId = (int16_t)id;
    itemDamage = (int16_t)damage;
    itemCount = (uint8_t)(count & 0xff);
    uint8_t sel = 0;
    if (!r.readU8(sel))
        return false;
    selectSlot = sel;
    return true;
}

} // namespace cursestone::network::protocol
