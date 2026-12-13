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
// BlockEventPacket implementation. Server->client only in practice;
// decode parses the same varint shape so a stray inbound packet cannot
// desync anything.
#include "BlockEventPacket.h"

namespace cursestone::network::protocol {

void BlockEventPacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeBlockCoords(x, y, z);
    w.writeVarI32(case1);
    w.writeVarI32(case2);
}

bool BlockEventPacket::decode(const uint8_t* data, size_t len) {
    PacketReader r(data, len);
    if (!r.readBlockCoords(x, y, z))
        return false;
    if (!r.readVarI32(case1))
        return false;
    return r.readVarI32(case2);
}

} // namespace cursestone::network::protocol
