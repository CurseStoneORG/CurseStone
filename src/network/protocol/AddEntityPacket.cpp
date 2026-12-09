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
// AddEntityPacket.cpp — encoder per the 1.1.x AddEntityPacket layout:
// eid twice as zigzag varints, unsigned-varint type, LE floats (pitch
// before yaw, plain degrees), empty attributes block, metadata block,
// empty link list.
#include "AddEntityPacket.h"

namespace cursestone::network::protocol {

void AddEntityPacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    // EntityUniqueID then EntityRuntimeID — one field written for both.
    w.writeVarI64(eid);
    w.writeVarI64(eid);
    w.writeVarU32((uint32_t)type);
    w.writeF32LE(x);
    w.writeF32LE(y);
    w.writeF32LE(z);
    w.writeF32LE(speedX);
    w.writeF32LE(speedY);
    w.writeF32LE(speedZ);
    w.writeF32LE(pitch);
    w.writeF32LE(yaw);
    w.writeVarU32(0); // empty attributes block
    writeEntityMetadata(out, metadata);
    w.writeVarU32(0); // no entity links
}

bool AddEntityPacket::decode(const uint8_t* data, size_t len) {
    (void)data;
    (void)len;
    return true; // server→client only
}

} // namespace cursestone::network::protocol
