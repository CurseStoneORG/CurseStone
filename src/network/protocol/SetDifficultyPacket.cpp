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
// SetDifficultyPacket.cpp — encode/decode.
// 1.1.x: difficulty travels as an unsigned varint.
#include "SetDifficultyPacket.h"

namespace cursestone::network::protocol {

void SetDifficultyPacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeVarU32(static_cast<uint32_t>(difficulty));
}

bool SetDifficultyPacket::decode(const uint8_t* data, size_t len) {
    PacketReader r(data, len);
    uint32_t d = 0;
    if (!r.readVarU32(d))
        return false;
    difficulty = static_cast<int32_t>(d);
    return true;
}

} // namespace cursestone::network::protocol
