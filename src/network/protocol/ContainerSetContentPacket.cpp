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
// ContainerSetContentPacket.cpp — encode (server→client).
//
// 1.1.x body: varint windowid, varint targetEid, varint slot count,
// each slot via writeItemSlot (id 0 serializes as a single zero varint,
// so empty slots stay one byte), then the hotbar tail — link indices
// only for windowid 0 with a non-empty hotbar list, otherwise a bare 0
// count. That trailing 0 is mandatory even with no slots.
#include "ContainerSetContentPacket.h"

namespace cursestone::network::protocol {

void ContainerSetContentPacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeVarU32(static_cast<uint32_t>(windowid));
    w.writeVarI64(targetEid);
    w.writeVarU32(static_cast<uint32_t>(slots.size()));
    for (const auto& s : slots) {
        // writeItemSlot: id 0 -> single zero varint (empty slot); else
        // zigzag id, zigzag ((damage << 8) | count), LE u16 nbt length +
        // nbt, then the two empty canPlaceOn / canDestroy lists. The
        // stack's raw NBT rides along so named items keep their label.
        w.writeItemSlot(s.id, s.meta, s.count, s.nbt);
    }
    // Trailing hotbar count.
    if (windowid == SPECIAL_INVENTORY && !hotbar.empty()) {
        w.writeVarU32(static_cast<uint32_t>(hotbar.size()));
        for (int32_t v : hotbar)
            w.writeVarI32(v);
    } else {
        w.writeVarU32(0);
    }
}

bool ContainerSetContentPacket::decode(const uint8_t* buf, size_t len) {
    PacketReader r(buf, len);
    uint32_t wid = 0;
    if (!r.readVarU32(wid))
        return false;
    windowid = (uint8_t)wid;
    if (!r.readVarI64(targetEid))
        return false;
    uint32_t n = 0;
    if (!r.readVarU32(n))
        return false;
    // Same u16 bound the protocol-84 decoder had: a hostile varint count
    // must not reach reserve().
    if (n > 65535)
        return false;
    slots.clear();
    slots.reserve(n);
    for (uint32_t i = 0; i < n; ++i) {
        uint16_t id = 0;
        uint16_t damage = 0;
        int count = 0;
        std::string nbt;
        if (!r.readItemSlot(id, damage, count, nbt))
            return false;
        cursestone::item::ItemStack s;
        s.id = id;
        s.count = (uint8_t)(count & 0xff);
        s.meta = (uint8_t)(damage & 0xff);
        s.nbt = nbt;
        slots.push_back(std::move(s));
    }
    uint32_t hn = 0;
    if (!r.readVarU32(hn))
        return false;
    if (hn > 65535)
        return false;
    hotbar.clear();
    hotbar.reserve(hn);
    for (uint32_t i = 0; i < hn; ++i) {
        int32_t v = 0;
        if (!r.readVarI32(v))
            return false;
        hotbar.push_back(v);
    }
    return true;
}

} // namespace cursestone::network::protocol
