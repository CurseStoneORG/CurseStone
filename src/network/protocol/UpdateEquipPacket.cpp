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
// UpdateEquipPacket.cpp — encode/decode. The window NBT rides the rest
// of the body verbatim, so decode hands the remaining bytes over as a
// copy.
#include "UpdateEquipPacket.h"

namespace cursestone::network::protocol {

void UpdateEquipPacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeU8(windowId);
    w.writeU8(windowType);
    w.writeVarI32(unknown);
    w.writeVarI64(entityUniqueId);
    w.writeBytes(reinterpret_cast<const uint8_t*>(namedtag.data()), namedtag.size());
}

bool UpdateEquipPacket::decode(const uint8_t* data, size_t len) {
    PacketReader r(data, len);
    if (!r.readU8(windowId) || !r.readU8(windowType))
        return false;
    if (!r.readVarI32(unknown) || !r.readVarI64(entityUniqueId))
        return false;
    namedtag.assign(reinterpret_cast<const char*>(r.ptr()), r.remaining());
    return true;
}

} // namespace cursestone::network::protocol
