/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| |   | | | | '__/ __|/ _ \`--. \ __/ _ \| '_ \ / _ \
| \__/\ |_| | |  \__ \  __/\__/ / || (_) | | | |  __/
 \____/\__,_|_|  |___/\___\____/ \__\___/|_| |_|\___|

 * CurseStone | Open Source server Software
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
#include "ChangeDimensionPacket.h"

namespace cursestone::network::protocol {

// 1.1.x wire format: zigzag-varint dimension, three little-endian floats
// (destination position) and the respawn flag byte.
void ChangeDimensionPacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeVarI32(dimension);
    w.writeF32LE(x);
    w.writeF32LE(y);
    w.writeF32LE(z);
    w.writeU8(respawn ? 1 : 0);
}

bool ChangeDimensionPacket::decode(const uint8_t* data, size_t len) {
    PacketReader r(data, len);
    if (!r.readVarI32(dimension))
        return false;
    if (!r.readF32LE(x))
        return false;
    if (!r.readF32LE(y))
        return false;
    if (!r.readF32LE(z))
        return false;
    uint8_t flag = 0;
    if (!r.readU8(flag))
        return false;
    respawn = (flag != 0);
    return true;
}

} // namespace cursestone::network::protocol
