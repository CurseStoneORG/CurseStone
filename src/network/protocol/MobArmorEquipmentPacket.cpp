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
// MobArmorEquipmentPacket.cpp — decode/encode (client→server).
//
// Protocol 113 body: zigzag varint eid, then four item slots in helmet,
// chestplate, leggings, boots order.
#include "MobArmorEquipmentPacket.h"

namespace cursestone::network::protocol {

void MobArmorEquipmentPacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeVarI64(eid);
    w.writeItemSlot((uint16_t)helmetId, (uint16_t)helmetDamage, helmetCount);
    w.writeItemSlot((uint16_t)chestplateId, (uint16_t)chestplateDamage, chestplateCount);
    w.writeItemSlot((uint16_t)leggingsId, (uint16_t)leggingsDamage, leggingsCount);
    w.writeItemSlot((uint16_t)bootsId, (uint16_t)bootsDamage, bootsCount);
}

bool MobArmorEquipmentPacket::decode(const uint8_t* buf, size_t len) {
    PacketReader r(buf, len);
    if (!r.readVarI64(eid))
        return false;
    std::string nbt;
    uint16_t id = 0, damage = 0;
    int count = 0;
    if (!r.readItemSlot(id, damage, count, nbt))
        return false;
    helmetId = (int16_t)id;
    helmetDamage = (int16_t)damage;
    helmetCount = (uint8_t)count;
    if (!r.readItemSlot(id, damage, count, nbt))
        return false;
    chestplateId = (int16_t)id;
    chestplateDamage = (int16_t)damage;
    chestplateCount = (uint8_t)count;
    if (!r.readItemSlot(id, damage, count, nbt))
        return false;
    leggingsId = (int16_t)id;
    leggingsDamage = (int16_t)damage;
    leggingsCount = (uint8_t)count;
    if (!r.readItemSlot(id, damage, count, nbt))
        return false;
    bootsId = (int16_t)id;
    bootsDamage = (int16_t)damage;
    bootsCount = (uint8_t)count;
    return true;
}

} // namespace cursestone::network::protocol
