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
// UpdateAttributesPacket.cpp — encode/decode.
//
// Protocol 113 layout: zigzag varint eid, unsigned varint entry count,
// then per entry four LE floats (min, max, value, defaultValue) and a
// varint-string name.
#include "UpdateAttributesPacket.h"

namespace cursestone::network::protocol {

void UpdateAttributesPacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeVarI64((int64_t)eid);
    w.writeVarU32((uint32_t)entries.size());
    for (const auto& e : entries) {
        w.writeF32LE(e.min);
        w.writeF32LE(e.max);
        w.writeF32LE(e.value);
        w.writeF32LE(e.defaultValue);
        w.writeString(e.name);
    }
}

bool UpdateAttributesPacket::decode(const uint8_t* data, size_t len) {
    PacketReader r(data, len);
    int64_t id = 0;
    if (!r.readVarI64(id))
        return false;
    eid = (uint64_t)id;
    uint32_t count = 0;
    if (!r.readVarU32(count))
        return false;
    entries.clear();
    for (uint32_t i = 0; i < count && !r.eof(); ++i) {
        Entry e;
        if (!r.readF32LE(e.min))
            return false;
        if (!r.readF32LE(e.max))
            return false;
        if (!r.readF32LE(e.value))
            return false;
        if (!r.readF32LE(e.defaultValue))
            return false;
        if (!r.readString(e.name))
            return false;
        entries.push_back(std::move(e));
    }
    return true;
}

} // namespace cursestone::network::protocol
