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
// SetEntityMotionPacket.cpp — encode/decode.
//
// Protocol 113 carries exactly one {zigzag varint eid, LE motX/motY/motZ}
// record per packet — encode() serializes the first record of `entities`
// (callers push exactly one), decode() reads a single record back.
#include "SetEntityMotionPacket.h"

namespace cursestone::network::protocol {

void SetEntityMotionPacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    // Degenerate empty list still emits a well-formed zero record.
    const Motion* m = entities.empty() ? nullptr : &entities.front();
    w.writeVarI64(m ? m->eid : 0);
    w.writeF32LE(m ? m->motX : 0.0f);
    w.writeF32LE(m ? m->motY : 0.0f);
    w.writeF32LE(m ? m->motZ : 0.0f);
}

bool SetEntityMotionPacket::decode(const uint8_t* data, size_t len) {
    PacketReader r(data, len);
    entities.clear();
    Motion m;
    if (!r.readVarI64(m.eid))
        return false;
    if (!r.readF32LE(m.motX))
        return false;
    if (!r.readF32LE(m.motY))
        return false;
    if (!r.readF32LE(m.motZ))
        return false;
    entities.push_back(m);
    return true;
}

} // namespace cursestone::network::protocol
