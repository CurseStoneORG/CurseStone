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
// BossEventPacket.cpp — encode/decode. The payload follows the type word:
// register/unregister carry a player eid, show carries the full bar
// description (title, health, texture words), health-percent and title
// carry their single value.
#include "BossEventPacket.h"

namespace cursestone::network::protocol {

void BossEventPacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeVarI64(eid);
    w.writeVarU32(type);
    switch (type) {
    case TYPE_REGISTER_PLAYER:
    case TYPE_UNREGISTER_PLAYER:
        w.writeVarI64(playerEid);
        break;
    case TYPE_SHOW:
        w.writeString(title);
        w.writeF32LE(healthPercent);
        w.writeU16LE(unknownShort);
        w.writeVarU32(color);
        w.writeVarU32(overlay);
        break;
    case TYPE_HEALTH_PERCENT:
        w.writeF32LE(healthPercent);
        break;
    case TYPE_TITLE:
        w.writeString(title);
        break;
    case TYPE_UNKNOWN_6:
        w.writeU16LE(unknownShort);
        w.writeVarU32(color);
        w.writeVarU32(overlay);
        break;
    case TYPE_TEXTURE:
        w.writeVarU32(color);
        w.writeVarU32(overlay);
        break;
    default:
        break;
    }
}

bool BossEventPacket::decode(const uint8_t* data, size_t len) {
    PacketReader r(data, len);
    if (!r.readVarI64(eid) || !r.readVarU32(type))
        return false;
    switch (type) {
    case TYPE_REGISTER_PLAYER:
    case TYPE_UNREGISTER_PLAYER:
        return r.readVarI64(playerEid);
    case TYPE_SHOW:
        if (!r.readString(title) || !r.readF32LE(healthPercent))
            return false;
        // The show body continues with the texture words the reference
        // server writes; tolerate a bare show too (some era clients sent
        // the shorter form).
        if (r.readU16LE(unknownShort) && r.readVarU32(color) && r.readVarU32(overlay))
            return true;
        return r.eof();
    case TYPE_HEALTH_PERCENT:
        return r.readF32LE(healthPercent);
    case TYPE_TITLE:
        return r.readString(title);
    case TYPE_UNKNOWN_6:
        if (!r.readU16LE(unknownShort))
            return false;
        [[fallthrough]];
    case TYPE_TEXTURE:
        return r.readVarU32(color) && r.readVarU32(overlay);
    default:
        return r.eof();
    }
}

} // namespace cursestone::network::protocol
