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
// UpdateTradePacket.cpp — encode/decode. The offers NBT rides the rest
// of the body verbatim, so decode hands the remaining bytes over as a
// copy.
#include "UpdateTradePacket.h"

namespace cursestone::network::protocol {

void UpdateTradePacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeU8(windowId);
    w.writeU8(windowType);
    w.writeVarI32(varint1);
    w.writeVarI32(varint2);
    w.writeU8(isWilling ? 1 : 0);
    w.writeVarI64(traderEid);
    w.writeVarI64(playerEid);
    w.writeString(displayName);
    w.writeBytes(reinterpret_cast<const uint8_t*>(offers.data()), offers.size());
}

bool UpdateTradePacket::decode(const uint8_t* data, size_t len) {
    PacketReader r(data, len);
    if (!r.readU8(windowId) || !r.readU8(windowType))
        return false;
    if (!r.readVarI32(varint1) || !r.readVarI32(varint2))
        return false;
    uint8_t willing = 0;
    if (!r.readU8(willing))
        return false;
    isWilling = willing != 0;
    if (!r.readVarI64(traderEid) || !r.readVarI64(playerEid))
        return false;
    if (!r.readString(displayName))
        return false;
    offers.assign(reinterpret_cast<const char*>(r.ptr()), r.remaining());
    return true;
}

} // namespace cursestone::network::protocol
