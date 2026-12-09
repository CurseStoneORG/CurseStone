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
// SetEntityDataPacket.cpp — encode/decode.
//
// Protocol 113 layout: zigzag varint eid, then the shared metadata block
// (unsigned varint count + per-entry (varint key, varint type, typed
// value) — see writeEntityMetadata()/readEntityMetadata() in
// DataPacket.cpp).
#include "SetEntityDataPacket.h"

namespace cursestone::network::protocol {

void SetEntityDataPacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeVarI64(eid);
    writeEntityMetadata(out, entries);
}

bool SetEntityDataPacket::decode(const uint8_t* data, size_t len) {
    PacketReader r(data, len);
    entries.clear();
    if (!r.readVarI64(eid))
        return false;
    return readEntityMetadata(r, entries);
}

} // namespace cursestone::network::protocol
