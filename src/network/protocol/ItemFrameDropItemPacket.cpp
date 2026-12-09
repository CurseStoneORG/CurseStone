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
// ItemFrameDropItemPacket implementation.
// 1.1.x: the body is only the frame's block position, read in normal
// x,y,z order via readBlockCoords (no item field anymore).
#include "ItemFrameDropItemPacket.h"

namespace cursestone::network::protocol {

void ItemFrameDropItemPacket::encode(std::vector<uint8_t>& out) const {
    (void)out;
}

bool ItemFrameDropItemPacket::decode(const uint8_t* buf, size_t len) {
    PacketReader r(buf, len);
    return r.readBlockCoords(x, y, z);
}

} // namespace cursestone::network::protocol
