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
#include "CommandStepPacket.h"

namespace cursestone::network::protocol {

void CommandStepPacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeString(command);
    w.writeString(overload);
    w.writeVarU32(step);
    w.writeVarU32(currentStep);
    w.writeU8(done ? 1 : 0);
    w.writeVarU64(clientId);
    w.writeString(inputJson);
    w.writeString(outputJson);
}

bool CommandStepPacket::decode(const uint8_t* data, size_t len) {
    PacketReader r(data, len);
    if (!r.readString(command) || !r.readString(overload))
        return false;
    if (!r.readVarU32(step) || !r.readVarU32(currentStep))
        return false;
    uint8_t d = 0;
    if (!r.readU8(d))
        return false;
    done = d != 0;
    if (!r.readVarU64(clientId))
        return false;
    if (!r.readString(inputJson) || !r.readString(outputJson))
        return false;
    return true;
}

} // namespace cursestone::network::protocol
