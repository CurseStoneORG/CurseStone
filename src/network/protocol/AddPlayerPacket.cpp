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
// AddPlayerPacket.cpp — encode/decode.
//
// Protocol 113 layout: UUID (4 LE i32, part1/part0/part3/part2), varint
// string username, eid zigzag varint twice, LE floats, rotation triple in
// pitch/headYaw/yaw order, held item slot, metadata block.
#include "AddPlayerPacket.h"

#include <cstdio>

namespace cursestone::network::protocol {

namespace {

// Renders the 16 stored identity bytes as the canonical dashed lowercase
// hex string PacketWriter::writeUuid expects.
std::string canonicalUuid(const std::array<uint8_t, 16>& b) {
    char buf[37];
    std::snprintf(buf, sizeof(buf),
                  "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
                  b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7], b[8], b[9],
                  b[10], b[11], b[12], b[13], b[14], b[15]);
    return buf;
}

// Lenient inverse of canonicalUuid(): skips dashes and any non-hex
// character, pairing the first 32 hex digits back into the 16 bytes.
void parseUuidHex(const std::string& s, std::array<uint8_t, 16>& out) {
    out.fill(0);
    auto nib = [](char c) -> int {
        if (c >= '0' && c <= '9')
            return c - '0';
        if (c >= 'a' && c <= 'f')
            return c - 'a' + 10;
        if (c >= 'A' && c <= 'F')
            return c - 'A' + 10;
        return -1;
    };
    uint8_t nibs[32];
    size_t n = 0;
    for (char c : s) {
        int v = nib(c);
        if (v < 0)
            continue;
        if (n >= 32)
            break;
        nibs[n++] = (uint8_t)v;
    }
    for (size_t i = 0; i + 1 < n; i += 2)
        out[i / 2] = (uint8_t)((nibs[i] << 4) | nibs[i + 1]);
}

} // namespace

void AddPlayerPacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeUuid(canonicalUuid(uuid));
    w.writeString(username);
    // EntityUniqueID then EntityRuntimeID — one field written for both.
    w.writeVarI64(eid);
    w.writeVarI64(eid);
    w.writeF32LE(x);
    w.writeF32LE(y);
    w.writeF32LE(z);
    w.writeF32LE(speedX);
    w.writeF32LE(speedY);
    w.writeF32LE(speedZ);
    // 1.1.x rotation order: pitch, headYaw, yaw.
    w.writeF32LE(pitch);
    w.writeF32LE(headYaw);
    w.writeF32LE(yaw);
    // Held item: viewers draw the hand item straight from the spawn packet.
    w.writeItemSlot((uint16_t)itemId, (uint16_t)itemDamage, itemCount, itemNbt);
    writeEntityMetadata(out, entries);
}

bool AddPlayerPacket::decode(const uint8_t* data, size_t len) {
    PacketReader r(data, len);
    std::string canonical;
    if (!r.readUuid(canonical))
        return false;
    parseUuidHex(canonical, uuid);
    if (!r.readString(username))
        return false;
    int64_t uniqueId = 0, runtimeId = 0;
    if (!r.readVarI64(uniqueId) || !r.readVarI64(runtimeId))
        return false;
    eid = runtimeId;
    if (!r.readF32LE(x) || !r.readF32LE(y) || !r.readF32LE(z))
        return false;
    if (!r.readF32LE(speedX) || !r.readF32LE(speedY) || !r.readF32LE(speedZ))
        return false;
    if (!r.readF32LE(pitch) || !r.readF32LE(headYaw) || !r.readF32LE(yaw))
        return false;
    std::string nbt;
    uint16_t id = 0, damage = 0;
    int count = 0;
    if (!r.readItemSlot(id, damage, count, nbt))
        return false;
    itemId = (int16_t)id;
    itemDamage = (int16_t)damage;
    itemCount = (uint8_t)count;
    itemNbt = std::move(nbt);
    entries.clear();
    return readEntityMetadata(r, entries);
}

} // namespace cursestone::network::protocol
