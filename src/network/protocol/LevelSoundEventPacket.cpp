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
#include "LevelSoundEventPacket.h"

namespace cursestone::network::protocol {

void LevelSoundEventPacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeU8(sound);
    w.writeF32LE(x);
    w.writeF32LE(y);
    w.writeF32LE(z);
    w.writeVarI32(extraData);
    w.writeVarI32(pitch);
    w.writeU8(babySound ? 1 : 0);
    w.writeU8(relativeVolumeDisabled ? 1 : 0);
}

bool LevelSoundEventPacket::decode(const uint8_t* data, size_t len) {
    PacketReader r(data, len);
    uint8_t s = 0;
    if (!r.readU8(s))
        return false;
    sound = s;
    if (!r.readF32LE(x) || !r.readF32LE(y) || !r.readF32LE(z))
        return false;
    if (!r.readVarI32(extraData) || !r.readVarI32(pitch))
        return false;
    uint8_t baby = 0, relative = 0;
    if (!r.readU8(baby) || !r.readU8(relative))
        return false;
    babySound = baby != 0;
    relativeVolumeDisabled = relative != 0;
    return true;
}

} // namespace cursestone::network::protocol
