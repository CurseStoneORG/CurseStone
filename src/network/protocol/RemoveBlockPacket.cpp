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
// RemoveBlockPacket.cpp — encode/decode.
//
// 1.1.x: the body is only the block position (zigzag x, unsigned y,
// zigzag z); the protocol-84 eid long no longer travels on this packet.
#include "RemoveBlockPacket.h"

namespace cursestone::network::protocol {

void RemoveBlockPacket::encode(std::vector<uint8_t>& out) const {
    // Serverbound only — nothing to encode.
    (void)out;
}

bool RemoveBlockPacket::decode(const uint8_t* data, size_t len) {
    PacketReader r(data, len);
    return r.readBlockCoords(x, y, z);
}

} // namespace cursestone::network::protocol
