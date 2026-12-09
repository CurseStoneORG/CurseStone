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
// LevelEventPacket.cpp — encode (server→client) / decode (client→server, unused).
//
// 1.1.x: zigzag-varint evid, three little-endian floats, zigzag-varint
// data. Body size varies with the varint widths (6-16 bytes typical).
#include "LevelEventPacket.h"

namespace cursestone::network::protocol {

void LevelEventPacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeVarI32(evid);
    w.writeF32LE(x);
    w.writeF32LE(y);
    w.writeF32LE(z);
    w.writeVarI32(data);
}

bool LevelEventPacket::decode(const uint8_t* buf, size_t len) {
    PacketReader r(buf, len);
    int32_t ev = 0;
    if (!r.readVarI32(ev))
        return false;
    evid = (int16_t)ev;
    if (!r.readF32LE(x))
        return false;
    if (!r.readF32LE(y))
        return false;
    if (!r.readF32LE(z))
        return false;
    return r.readVarI32(data);
}

} // namespace cursestone::network::protocol
