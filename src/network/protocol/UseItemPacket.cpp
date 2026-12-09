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
// UseItemPacket.cpp — encode/decode.
//
// 1.1.x body: block coords, blockId varint, face varint, cursor + player
// positions as little-endian floats, slot varint, then the 1.1.x item
// slot (readItemSlot: zigzag id, zigzag (damage<<8)|count, LE u16 nbt
// length + nbt, canPlaceOn / canDestroy lists).
#include "UseItemPacket.h"

namespace cursestone::network::protocol {

void UseItemPacket::encode(std::vector<uint8_t>& out) const {
    // Serverbound only — nothing to encode.
    (void)out;
}

bool UseItemPacket::decode(const uint8_t* data, size_t len) {
    PacketReader r(data, len);
    if (!r.readBlockCoords(x, y, z))
        return false;
    if (!r.readVarU32(blockId))
        return false;
    int32_t faceVal = 0;
    if (!r.readVarI32(faceVal))
        return false;
    face = (uint8_t)faceVal;
    if (!r.readF32LE(fx))
        return false;
    if (!r.readF32LE(fy))
        return false;
    if (!r.readF32LE(fz))
        return false;
    if (!r.readF32LE(posX))
        return false;
    if (!r.readF32LE(posY))
        return false;
    if (!r.readF32LE(posZ))
        return false;
    if (!r.readVarI32(slot))
        return false;
    uint16_t id = 0;
    uint16_t damage = 0;
    int count = 0;
    std::string nbt; // the used item's NBT blob — decoded, not consumed
    if (!r.readItemSlot(id, damage, count, nbt))
        return false;
    itemId = (int16_t)id;
    itemDamage = (int16_t)damage;
    itemCount = (uint8_t)(count & 0xff);
    return true;
}

} // namespace cursestone::network::protocol
