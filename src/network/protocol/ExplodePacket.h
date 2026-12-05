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
// ExplodePacket.h — client-side explosion/shockwave effect.
//
// Wire format (protocol 84, verified against the reference implementation
// ExplodePacket):
//   [Float BE] x, y, z
//   [Float BE] radius
//   [Int   BE] records count
//   [Int   BE] record x, y, z   — per record, the destroyed block offset
//                                from the blast source cell
// The client renders the whole blast from this one packet (the shockwave
// plus the per-record destruction effects), so a blast costs one packet
// regardless of how many blocks it removed.
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <vector>
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API ExplodePacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return EXPLODE_PACKET;
    }

    /// @brief One destroyed-block offset carried in the record list.
    struct Record {
        int32_t x = 0, y = 0, z = 0;
    };

    float x = 0, y = 0, z = 0;
    float radius = 0;
    std::vector<Record> records;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
