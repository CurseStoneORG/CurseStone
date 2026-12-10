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
// PlaySoundPacket.cpp — encode/decode.
// 1.1.x: the sound name is a varint-length string, the position travels
// as three fully signed varints pre-multiplied by 8, and volume/pitch
// are little-endian floats.
#include "PlaySoundPacket.h"

namespace cursestone::network::protocol {

void PlaySoundPacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeString(sound);
    w.writeSignedBlockCoords((int32_t)(x * 8.0f), (int32_t)(y * 8.0f),
                             (int32_t)(z * 8.0f));
    w.writeF32LE(volume);
    w.writeF32LE(pitch);
}

bool PlaySoundPacket::decode(const uint8_t* data, size_t len) {
    PacketReader r(data, len);
    if (!r.readString(sound))
        return false;
    int32_t bx = 0, by = 0, bz = 0;
    if (!r.readSignedBlockCoords(bx, by, bz))
        return false;
    x = (float)bx / 8.0f;
    y = (float)by / 8.0f;
    z = (float)bz / 8.0f;
    if (!r.readF32LE(volume) || !r.readF32LE(pitch))
        return false;
    return true;
}

} // namespace cursestone::network::protocol
