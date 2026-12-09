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
// TextPacket.cpp — encode/decode.
//
// 1.1.x: every string is an unsigned-varint length prefix + bytes
// (writeString / readString); the translation parameter count is a VarUInt.
#include "TextPacket.h"

#include <cstdint>

namespace cursestone::network::protocol {

void TextPacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeU8(type);
    switch (type) {
    case TYPE_POPUP:
    case TYPE_CHAT:
    case TYPE_WHISPER:
        w.writeString(source);
        // fall through — write message next
        [[fallthrough]];
    case TYPE_RAW:
    case TYPE_TIP:
    case TYPE_SYSTEM:
        w.writeString(message);
        break;
    case TYPE_TRANSLATION:
        w.writeString(message);
        w.writeVarU32(static_cast<uint32_t>(parameters.size()));
        for (const auto& p : parameters)
            w.writeString(p);
        break;
    default:
        // Unknown type — emit raw message to keep wire shape consistent.
        w.writeString(message);
        break;
    }
}

bool TextPacket::decode(const uint8_t* data, size_t len) {
    PacketReader r(data, len);
    if (!r.readU8(type))
        return false;
    switch (type) {
    case TYPE_POPUP:
    case TYPE_CHAT:
    case TYPE_WHISPER:
        if (!r.readString(source))
            return false;
        // fall through
        [[fallthrough]];
    case TYPE_RAW:
    case TYPE_TIP:
    case TYPE_SYSTEM:
        return r.readString(message);
    case TYPE_TRANSLATION:
        if (!r.readString(message))
            return false;
        uint32_t count;
        if (!r.readVarU32(count))
            return false;
        // Hostile count guard: legit translation lines never carry more
        // than a handful of parameters.
        if (count > 64)
            return false;
        parameters.clear();
        parameters.reserve(count);
        for (uint32_t i = 0; i < count; ++i) {
            std::string p;
            if (!r.readString(p))
                return false;
            parameters.push_back(std::move(p));
        }
        return true;
    }
    return false;
}

} // namespace cursestone::network::protocol
