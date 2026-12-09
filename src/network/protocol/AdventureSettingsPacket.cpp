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
// AdventureSettingsPacket.cpp — encode/decode (two unsigned varints).
#include "AdventureSettingsPacket.h"

namespace cursestone::network::protocol {

void AdventureSettingsPacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeVarU32(flags);
    w.writeVarU32(userPermission);
}

bool AdventureSettingsPacket::decode(const uint8_t* data, size_t len) {
    PacketReader r(data, len);
    uint32_t f = 0, p = 0;
    if (!r.readVarU32(f))
        return false;
    if (!r.readVarU32(p))
        return false;
    flags = f;
    userPermission = p;
    return true;
}

} // namespace cursestone::network::protocol
