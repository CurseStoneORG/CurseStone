/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| \__/\ |_| | |  \__ \  __/ _ \`--. \ __/ _ \| '_ \ / _ \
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
// AddPaintingPacket.cpp — encode/decode.
#include "AddPaintingPacket.h"

namespace cursestone::network::protocol {

void AddPaintingPacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeVarI64(eid);
    w.writeVarI64(eid);
    w.writeBlockCoords(x, y, z);
    w.writeVarI32(direction);
    w.writeString(title);
}

bool AddPaintingPacket::decode(const uint8_t* data, size_t len) {
    PacketReader r(data, len);
    int64_t uniqueId = 0;
    if (!r.readVarI64(uniqueId) || !r.readVarI64(eid))
        return false;
    if (!r.readBlockCoords(x, y, z))
        return false;
    if (!r.readVarI32(direction))
        return false;
    return r.readString(title);
}

} // namespace cursestone::network::protocol
