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
// MovePlayerPacket.cpp — encode/decode.
//
// Protocol 113: zigzag varint eid, LE floats (pitch, yaw, bodyYaw order),
// mode + onGround bytes, ridingEid varint, and the two LE u32 teleport
// fields when mode == MODE_TELEPORT.
#include "MovePlayerPacket.h"

namespace cursestone::network::protocol {

void MovePlayerPacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeVarI64(eid);
    w.writeF32LE(x);
    w.writeF32LE(y);
    w.writeF32LE(z);
    // 1.1.x field order: pitch, yaw, bodyYaw. The header field names stay
    // yaw/bodyYaw/pitch — only the wire order changed.
    w.writeF32LE(pitch);
    w.writeF32LE(yaw);
    w.writeF32LE(bodyYaw);
    w.writeU8(mode);
    w.writeU8(onGround ? 1 : 0);
    w.writeVarI64(ridingEid);
    if (mode == MODE_TELEPORT) {
        w.writeU32LE((uint32_t)teleportCause);
        w.writeU32LE((uint32_t)teleportItem);
    }
}

bool MovePlayerPacket::decode(const uint8_t* data, size_t len) {
    PacketReader r(data, len);
    uint8_t og = 0;
    if (!r.readVarI64(eid))
        return false;
    if (!r.readF32LE(x))
        return false;
    if (!r.readF32LE(y))
        return false;
    if (!r.readF32LE(z))
        return false;
    if (!r.readF32LE(pitch))
        return false;
    if (!r.readF32LE(yaw))
        return false;
    if (!r.readF32LE(bodyYaw))
        return false;
    if (!r.readU8(mode))
        return false;
    if (!r.readU8(og))
        return false;
    onGround = (og != 0);
    if (!r.readVarI64(ridingEid))
        return false;
    if (mode == MODE_TELEPORT) {
        uint32_t cause = 0, item = 0;
        if (!r.readU32LE(cause) || !r.readU32LE(item))
            return false;
        teleportCause = (int)cause;
        teleportItem = (int)item;
    }
    return true;
}

} // namespace cursestone::network::protocol
