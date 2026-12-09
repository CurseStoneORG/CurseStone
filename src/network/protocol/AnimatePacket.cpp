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
// AnimatePacket.cpp — decode/encode.
//
// Protocol 113 field order: zigzag varint action, zigzag varint eid, then
// the rowingTime float for the rowing actions (128/129).
#include "AnimatePacket.h"

namespace cursestone::network::protocol {

void AnimatePacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeVarI32((int32_t)action);
    w.writeVarI64(eid);
    if (action == ANIMATE_ACTION_ROW_RIGHT || action == ANIMATE_ACTION_ROW_LEFT)
        w.writeF32LE(rowingTime);
}

bool AnimatePacket::decode(const uint8_t* data, size_t len) {
    PacketReader r(data, len);
    int32_t a = 0;
    if (!r.readVarI32(a))
        return false;
    action = (uint32_t)a;
    if (!r.readVarI64(eid))
        return false;
    if (action == ANIMATE_ACTION_ROW_RIGHT || action == ANIMATE_ACTION_ROW_LEFT)
        return r.readF32LE(rowingTime);
    rowingTime = 0.0f;
    return true;
}

} // namespace cursestone::network::protocol
