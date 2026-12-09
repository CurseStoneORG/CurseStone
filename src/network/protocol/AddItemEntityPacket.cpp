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
// AddItemEntityPacket.cpp — encode/decode (server→client).
//
// Protocol 113 layout: eid twice as zigzag varints, item slot, LE floats,
// metadata block.
#include "AddItemEntityPacket.h"

namespace cursestone::network::protocol {

void AddItemEntityPacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    // EntityUniqueID then EntityRuntimeID — one field written for both.
    w.writeVarI64(eid);
    w.writeVarI64(eid);
    w.writeItemSlot((uint16_t)itemId, (uint16_t)itemDamage, itemCount, itemNbt);
    w.writeF32LE(x);
    w.writeF32LE(y);
    w.writeF32LE(z);
    w.writeF32LE(speedX);
    w.writeF32LE(speedY);
    w.writeF32LE(speedZ);
    writeEntityMetadata(out, entries);
}

bool AddItemEntityPacket::decode(const uint8_t* buf, size_t len) {
    PacketReader r(buf, len);
    int64_t uniqueId = 0, runtimeId = 0;
    if (!r.readVarI64(uniqueId) || !r.readVarI64(runtimeId))
        return false;
    eid = runtimeId;
    uint16_t id = 0, damage = 0;
    int count = 0;
    if (!r.readItemSlot(id, damage, count, itemNbt))
        return false;
    itemId = (int16_t)id;
    itemDamage = (int16_t)damage;
    itemCount = (uint8_t)count;
    if (!r.readF32LE(x))
        return false;
    if (!r.readF32LE(y))
        return false;
    if (!r.readF32LE(z))
        return false;
    if (!r.readF32LE(speedX))
        return false;
    if (!r.readF32LE(speedY))
        return false;
    if (!r.readF32LE(speedZ))
        return false;
    entries.clear();
    return readEntityMetadata(r, entries);
}

} // namespace cursestone::network::protocol
