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
// UpdateBlockPacket.h — server→client block change broadcast.
//
// Wire format (MCPE 1.1.x, id 0x16) — one record per packet. The era
// client's read (UpdateBlockPacket::read, RakNet BitStream 32-bit reads
// with byte reversal) takes the position as two fixed big-endian int32s
// followed by a byte-height, so the record keeps the legacy shape:
//   [Int32 BE] x
//   [Int32 BE] z
//   [Byte    ] y
//   [Byte    ] blockId
//   [Byte    ] (flags << 4) | blockData   <-- ONE byte
//
// *** flags AND blockData share the low byte (flags in the HIGH
// nibble, block data in the LOW nibble) — same packing as protocol 84,
// unchanged by the 1.1.x migration: the client's only parse path for
// this packet is the fixed-int one. ***
//
// Flag values follow the era reference, which uses FLAG_ALL_PRIORITY
// (0x0B) for both useBreakOn (Level) and block placement (Level).
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <vector>
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API UpdateBlockPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return UPDATE_BLOCK_PACKET;
    }

    // Flag bits (the era reference UpdateBlockPacket constants).
    static constexpr uint8_t FLAG_NONE = 0b0000;
    static constexpr uint8_t FLAG_NEIGHBORS = 0b0001;
    static constexpr uint8_t FLAG_NETWORK = 0b0010;
    static constexpr uint8_t FLAG_NOGRAPHIC = 0b0100;
    static constexpr uint8_t FLAG_PRIORITY = 0b1000;

    static constexpr uint8_t FLAG_ALL = (FLAG_NEIGHBORS | FLAG_NETWORK);     // 0x03
    static constexpr uint8_t FLAG_ALL_PRIORITY = (FLAG_ALL | FLAG_PRIORITY); // 0x0B

    int32_t x = 0, z = 0;
    uint8_t y = 0;
    uint8_t blockId = 0;
    // Only the low 4 bits travel on the wire — MCPE block damage is 0..15.
    uint8_t blockData = 0;
    // Default matches the era reference's break/place path (FLAG_ALL_PRIORITY) so a
    // call site that forgets to set it still produces a visible update.
    uint8_t flags = FLAG_ALL_PRIORITY;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol