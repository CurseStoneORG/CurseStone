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
// ExplodePacket.cpp — encoder per the 1.1.x ExplodePacket layout:
// LE floats, fixed-point radius (radius * 32) as a zigzag varint,
// unsigned varint record count, then the signed block-offset records.
#include "ExplodePacket.h"

namespace cursestone::network::protocol {

void ExplodePacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeF32LE(x);
    w.writeF32LE(y);
    w.writeF32LE(z);
    w.writeVarI32((int32_t)(radius * 32.0f)); // fixed-point radius
    w.writeVarU32((uint32_t)records.size());
    for (const Record& r : records)
        w.writeSignedBlockCoords(r.x, r.y, r.z);
}

bool ExplodePacket::decode(const uint8_t* data, size_t len) {
    PacketReader r(data, len);
    if (!r.readF32LE(x))
        return false;
    if (!r.readF32LE(y))
        return false;
    if (!r.readF32LE(z))
        return false;
    int32_t fixedRadius = 0;
    if (!r.readVarI32(fixedRadius))
        return false;
    radius = (float)fixedRadius / 32.0f;
    uint32_t count = 0;
    if (!r.readVarU32(count))
        return false;
    records.clear();
    for (uint32_t i = 0; i < count; ++i) {
        Record rec;
        if (!r.readSignedBlockCoords(rec.x, rec.y, rec.z))
            return false;
        records.push_back(rec);
    }
    return true;
}

} // namespace cursestone::network::protocol
