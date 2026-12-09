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
// CraftingEventPacket — implementation (decode client->server).
//
// 1.1.x body: windowId byte, zigzag-varint type, the recipe UUID via
// readUuid (canonical dashed hex; hex-parsed back into the 16 raw bytes
// the recipe lookup matches on), then two varint-length item-slot lists
// (input, output) capped at 128 entries per side so a hostile packet
// cannot force a giant vector.
#include "CraftingEventPacket.h"

namespace cursestone::network::protocol {
namespace {

// Cap on the per-list entry counts, mirroring the reference server.
constexpr int32_t kMaxCraftingItems = 128;

// Dashed canonical hex form -> 16 canonical-order bytes (the inverse of
// the uuidToCanonical shaping CraftingDataPacket applies before
// writeUuid; readUuid returns the same string that was written).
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

// 1.1.x item slot -> ItemStack (readItemSlot shape).
bool readSlot(PacketReader& r, cursestone::item::ItemStack& out) {
    uint16_t id = 0;
    uint16_t damage = 0;
    int count = 0;
    std::string nbt;
    if (!r.readItemSlot(id, damage, count, nbt))
        return false;
    out.id = id;
    out.count = (uint8_t)(count & 0xff);
    out.meta = (uint8_t)(damage & 0xff);
    out.nbt = nbt;
    return true;
}

} // namespace

void CraftingEventPacket::encode(std::vector<uint8_t>&) const {
    // No-op — the server never sends this packet.
}

bool CraftingEventPacket::decode(const uint8_t* data, size_t len) {
    PacketReader r(data, len);
    if (!r.readU8(windowId))
        return false;
    if (!r.readVarI32(type))
        return false;
    if (!r.readUuid(uuid))
        return false;
    if (!canonicalToUuid(uuid, id))
        return false;

    uint32_t n = 0;
    if (!r.readVarU32(n))
        return false;
    input.clear();
    for (uint32_t i = 0; i < n && i < (uint32_t)kMaxCraftingItems; ++i) {
        cursestone::item::ItemStack s;
        if (!readSlot(r, s))
            return false;
        input.push_back(std::move(s));
    }

    if (!r.readVarU32(n))
        return false;
    output.clear();
    for (uint32_t i = 0; i < n && i < (uint32_t)kMaxCraftingItems; ++i) {
        cursestone::item::ItemStack s;
        if (!readSlot(r, s))
            return false;
        output.push_back(std::move(s));
    }
    return true;
}

} // namespace cursestone::network::protocol
