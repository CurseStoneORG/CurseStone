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
// SpawnExperienceOrbPacket.cpp — encode/decode.
#include "SpawnExperienceOrbPacket.h"

namespace cursestone::network::protocol {

void SpawnExperienceOrbPacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeF32LE(x);
    w.writeF32LE(y);
    w.writeF32LE(z);
    w.writeVarI32(amount);
}

bool SpawnExperienceOrbPacket::decode(const uint8_t* data, size_t len) {
    PacketReader r(data, len);
    if (!r.readF32LE(x) || !r.readF32LE(y) || !r.readF32LE(z))
        return false;
    return r.readVarI32(amount);
}

} // namespace cursestone::network::protocol
