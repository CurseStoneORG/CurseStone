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
// CameraPacket.cpp — encode/decode.
#include "CameraPacket.h"

namespace cursestone::network::protocol {

void CameraPacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeVarI64(cameraUniqueId);
    w.writeVarI64(playerUniqueId);
}

bool CameraPacket::decode(const uint8_t* data, size_t len) {
    PacketReader r(data, len);
    if (!r.readVarI64(cameraUniqueId))
        return false;
    return r.readVarI64(playerUniqueId);
}

} // namespace cursestone::network::protocol
