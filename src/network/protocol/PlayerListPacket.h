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
// PlayerListPacket.h — sync the server-side player list (tab list) to client.
//
// Wire format (MCPE 1.1.x, id 0x3f) — on 1.1.x this packet is the ONLY
// skin carrier: AddPlayer no longer transports skin bytes, so a client
// cannot render a peer until this packet delivers the skin:
//   [1 byte ID 0x3f]
//   [Uint8] type     (0=ADD, 1=REMOVE)
//   [VarUInt] count
//   for each entry:
//     if (type == ADD):
//       [UUID]      uuid    (four little-endian ints, part1/part0/part3/part2
//                            order — the swapped-LE layout of the canonical form)
//       [Zigzag VarI64] eid
//       [String]    name
//       [String]    skinId
//       [String]    skinData (the player's skin blob, never empty)
//     else:
//       [UUID]      uuid
//
// ("String" = unsigned-varint length + bytes; "UUID" = the 16-byte
// swapped-LE form read/written by readUuid/writeUuid.) An empty skin blob
// makes the 1.1.x client fall back to a broken/blank texture, so entries
// must always carry the decoded skin data.
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <vector>
#include <cstdint>
#include <array>
#include <string>

namespace cursestone::network::protocol {

class CS_API PlayerListPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return PLAYER_LIST_PACKET;
    }

    static constexpr uint8_t TYPE_ADD = 0;
    static constexpr uint8_t TYPE_REMOVE = 1;

    struct Entry {
        std::array<uint8_t, 16> uuid{};
        int64_t eid = 0;
        std::string name;
        std::string skinId;   // the player's own SkinId from its login
        std::string skinData; // its decoded SkinData blob (never empty)
    };

    uint8_t type = TYPE_ADD;
    std::vector<Entry> entries;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
