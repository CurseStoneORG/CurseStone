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
// ClientboundMapItemDataPacket.cpp — encode/decode. The type word gates
// the three sections; a type of 0 derives its bits from the filled
// members so a sender never writes an inconsistent flag set.
#include "ClientboundMapItemDataPacket.h"

namespace cursestone::network::protocol {

void ClientboundMapItemDataPacket::encode(std::vector<uint8_t>& out) const {
    uint32_t typeWord = type;
    if (typeWord == 0) {
        if (!eids.empty())
            typeWord |= BITFLAG_ENTITY_UPDATE;
        if (!decorations.empty())
            typeWord |= BITFLAG_DECORATION_UPDATE;
        if (!colors.empty())
            typeWord |= BITFLAG_TEXTURE_UPDATE;
    }

    PacketWriter w(out);
    w.writeVarI64(mapId);
    w.writeVarU32(typeWord);
    if ((typeWord & BITFLAG_ENTITY_UPDATE) != 0) {
        w.writeVarU32((uint32_t)eids.size());
        for (int64_t id : eids)
            w.writeVarI64(id);
    }
    if ((typeWord & (BITFLAG_TEXTURE_UPDATE | BITFLAG_DECORATION_UPDATE)) != 0)
        w.writeU8(scale);
    if ((typeWord & BITFLAG_DECORATION_UPDATE) != 0) {
        w.writeVarU32((uint32_t)decorations.size());
        for (const Decoration& d : decorations) {
            w.writeVarI32(d.rotationImage);
            w.writeU8(d.xOffset);
            w.writeU8(d.yOffset);
            w.writeString(d.label);
            w.writeU32LE(d.color);
        }
    }
    if ((typeWord & BITFLAG_TEXTURE_UPDATE) != 0) {
        w.writeVarI32(width);
        w.writeVarI32(height);
        w.writeVarI32(xOffset);
        w.writeVarI32(yOffset);
        for (uint32_t color : colors)
            w.writeVarU32(color);
    }
}

bool ClientboundMapItemDataPacket::decode(const uint8_t* data, size_t len) {
    PacketReader r(data, len);
    if (!r.readVarI64(mapId) || !r.readVarU32(type))
        return false;
    if ((type & BITFLAG_ENTITY_UPDATE) != 0) {
        uint32_t count = 0;
        if (!r.readVarU32(count))
            return false;
        eids.clear();
        for (uint32_t i = 0; i < count && !r.eof(); ++i) {
            int64_t id = 0;
            if (!r.readVarI64(id))
                return false;
            eids.push_back(id);
        }
    }
    if ((type & (BITFLAG_DECORATION_UPDATE | BITFLAG_TEXTURE_UPDATE)) != 0) {
        if (!r.readU8(scale))
            return false;
    }
    if ((type & BITFLAG_DECORATION_UPDATE) != 0) {
        uint32_t count = 0;
        if (!r.readVarU32(count))
            return false;
        decorations.clear();
        for (uint32_t i = 0; i < count && !r.eof(); ++i) {
            Decoration d;
            if (!r.readVarI32(d.rotationImage))
                return false;
            if (!r.readU8(d.xOffset) || !r.readU8(d.yOffset))
                return false;
            if (!r.readString(d.label))
                return false;
            if (!r.readU32LE(d.color))
                return false;
            decorations.push_back(std::move(d));
        }
    }
    if ((type & BITFLAG_TEXTURE_UPDATE) != 0) {
        if (!r.readVarI32(width) || !r.readVarI32(height))
            return false;
        if (!r.readVarI32(xOffset) || !r.readVarI32(yOffset))
            return false;
        colors.clear();
        const size_t total = (size_t)width * (size_t)height;
        colors.reserve(total);
        for (size_t i = 0; i < total && !r.eof(); ++i) {
            uint32_t color = 0;
            if (!r.readVarU32(color))
                return false;
            colors.push_back(color);
        }
    }
    return true;
}

} // namespace cursestone::network::protocol
