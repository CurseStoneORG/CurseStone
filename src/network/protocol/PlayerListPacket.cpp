/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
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
// PlayerListPacket.cpp — encode/decode.
//
// 1.1.x: type byte + varint count; ADD entries carry the swapped-LE UUID,
// zigzag-varint eid and varint-prefixed name/skinId/skinData strings. The
// Entry stores the UUID as the 16 canonical-order bytes callers build with
// Player::parseUuidBytes, so encode/decode convert to/from the canonical
// dashed hex form that writeUuid/readUuid speak.
#include "PlayerListPacket.h"

#include <cstdio>

namespace cursestone::network::protocol {
namespace {

// 16 canonical-order bytes -> dashed lowercase hex form (8-4-4-4-12).
std::string uuidToCanonical(const std::array<uint8_t, 16>& b) {
    char buf[40];
    std::snprintf(buf, sizeof(buf),
                  "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
                  b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7],
                  b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);
    return std::string(buf);
}

// Dashed canonical hex form -> 16 canonical-order bytes (inverse of
// uuidToCanonical; writeUuid/readUuid round-trip the same string).
bool canonicalToUuid(const std::string& s, std::array<uint8_t, 16>& out) {
    std::string hex;
    hex.reserve(32);
    for (char c : s) {
        if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))
            hex.push_back(c);
    }
    if (hex.size() < 32)
        return false;
    auto nib = [](char c) -> uint8_t {
        if (c >= '0' && c <= '9')
            return (uint8_t)(c - '0');
        return (uint8_t)((c | 0x20) - 'a' + 10);
    };
    for (int i = 0; i < 16; ++i)
        out[i] = (uint8_t)((nib(hex[i * 2]) << 4) | nib(hex[i * 2 + 1]));
    return true;
}

} // namespace

void PlayerListPacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeU8(type);
    w.writeVarU32(static_cast<uint32_t>(entries.size()));
    for (const auto& e : entries) {
        w.writeUuid(uuidToCanonical(e.uuid));
        if (type == TYPE_ADD) {
            w.writeVarI64(e.eid);
            w.writeString(e.name);
            w.writeString(e.skinId);
            w.writeString(std::string(e.skinData.begin(), e.skinData.end()));
        }
    }
}

bool PlayerListPacket::decode(const uint8_t* data, size_t len) {
    PacketReader r(data, len);
    uint32_t count = 0;
    if (!r.readU8(type))
        return false;
    if (!r.readVarU32(count))
        return false;
    // Legit lists never exceed the u16 player-id space; anything larger is
    // a hostile count that must not reach reserve().
    if (count > 65535)
        return false;
    entries.clear();
    entries.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        Entry e;
        std::string uuidHex;
        if (!r.readUuid(uuidHex))
            return false;
        if (!canonicalToUuid(uuidHex, e.uuid))
            return false;
        if (type == TYPE_ADD) {
            if (!r.readVarI64(e.eid))
                return false;
            if (!r.readString(e.name))
                return false;
            if (!r.readString(e.skinId))
                return false;
            std::string skin;
            if (!r.readString(skin))
                return false;
            e.skinData = skin;
        }
        entries.push_back(std::move(e));
    }
    return true;
}

} // namespace cursestone::network::protocol
