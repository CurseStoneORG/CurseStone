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
// CommandBlockUpdatePacket.cpp — encode/decode. The body switches on the
// isBlock byte before the fixed string tail.
#include "CommandBlockUpdatePacket.h"

namespace cursestone::network::protocol {

void CommandBlockUpdatePacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeU8(isBlock ? 1 : 0);
    if (isBlock) {
        w.writeBlockCoords(x, y, z);
        w.writeVarU32(commandBlockMode);
        w.writeU8(isRedstoneMode ? 1 : 0);
        w.writeU8(isConditional ? 1 : 0);
        w.writeVarI64(minecartEid);
    }
    w.writeString(command);
    w.writeString(lastOutput);
    w.writeString(name);
    w.writeU8(shouldTrackOutput ? 1 : 0);
}

bool CommandBlockUpdatePacket::decode(const uint8_t* data, size_t len) {
    PacketReader r(data, len);
    uint8_t blockFlag = 0;
    if (!r.readU8(blockFlag))
        return false;
    isBlock = blockFlag != 0;
    if (isBlock) {
        if (!r.readBlockCoords(x, y, z))
            return false;
        if (!r.readVarU32(commandBlockMode))
            return false;
        uint8_t redstone = 0, conditional = 0;
        if (!r.readU8(redstone) || !r.readU8(conditional))
            return false;
        isRedstoneMode = redstone != 0;
        isConditional = conditional != 0;
        if (!r.readVarI64(minecartEid))
            return false;
    }
    if (!r.readString(command) || !r.readString(lastOutput))
        return false;
    if (!r.readString(name))
        return false;
    uint8_t track = 0;
    if (!r.readU8(track))
        return false;
    shouldTrackOutput = track != 0;
    return true;
}

} // namespace cursestone::network::protocol
