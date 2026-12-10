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
// AddHangingEntityPacket.cpp — encode/decode. The block position rides
// the 1.1.x signed-x/unsigned-y/signed-z varint triple.
#include "AddHangingEntityPacket.h"

namespace cursestone::network::protocol {

void AddHangingEntityPacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeVarI64(entityUniqueId);
    w.writeVarI64(entityRuntimeId);
    w.writeBlockCoords(x, y, z);
    w.writeVarI32(direction);
}

bool AddHangingEntityPacket::decode(const uint8_t* data, size_t len) {
    PacketReader r(data, len);
    if (!r.readVarI64(entityUniqueId) || !r.readVarI64(entityRuntimeId))
        return false;
    if (!r.readBlockCoords(x, y, z))
        return false;
    return r.readVarI32(direction);
}

} // namespace cursestone::network::protocol
