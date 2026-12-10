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
// SetTitlePacket.cpp — encode/decode.
// 1.1.x: every field is a varint except the title string, which carries
// a varint length prefix.
#include "SetTitlePacket.h"

namespace cursestone::network::protocol {

void SetTitlePacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeVarI32(type);
    w.writeString(title);
    w.writeVarI32(fadeInDuration);
    w.writeVarI32(duration);
    w.writeVarI32(fadeOutDuration);
}

bool SetTitlePacket::decode(const uint8_t* data, size_t len) {
    PacketReader r(data, len);
    if (!r.readVarI32(type) || !r.readString(title))
        return false;
    if (!r.readVarI32(fadeInDuration) || !r.readVarI32(duration) ||
        !r.readVarI32(fadeOutDuration))
        return false;
    return true;
}

} // namespace cursestone::network::protocol
