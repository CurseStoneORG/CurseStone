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
// ClientboundMapItemDataPacket.h — clientbound. The full state of one
// held map: tracked player ids, decorations and the pixel texture, each
// gated by its bit inside the type word the reference client tests.
//
// Wire format (MCPE 1.1.x, id 0x43):
//   [1 byte ID 0x43]
//   [VarInt]           mapId
//   [Unsigned VarInt]  type (bit 2 texture, bit 3 decorations, bit 4
//                      entity ids)
//   entity ids bit:    [Unsigned VarInt] count, [VarInt] per id
//   texture bit:       [Byte] scale
//   decorations bit:   [Byte] scale, then per decoration [VarInt]
//                      rotation/image packed, [Byte] xOffset, [Byte]
//                      yOffset, [String] label, [Int32 LE] color
//   texture bit:       [VarInt] width, [VarInt] height, [VarInt]
//                      xOffset, [VarInt] yOffset, width*height x
//                      [Unsigned VarInt] ABGR pixel
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <string>
#include <vector>
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API ClientboundMapItemDataPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return CLIENTBOUND_MAP_ITEM_DATA;
    }

    static constexpr uint32_t BITFLAG_TEXTURE_UPDATE = 0x02;
    static constexpr uint32_t BITFLAG_DECORATION_UPDATE = 0x04;
    static constexpr uint32_t BITFLAG_ENTITY_UPDATE = 0x08;

    // One decoration row: rotation/image word, offsets, label and the
    // packed ARGB color.
    struct Decoration {
        int32_t rotationImage = 0;
        uint8_t xOffset = 0;
        uint8_t yOffset = 0;
        std::string label;
        uint32_t color = 0;
    };

    int64_t mapId = 0;
    // 0 lets encode() derive the bit word from the filled members.
    uint32_t type = 0;
    std::vector<int64_t> eids;
    uint8_t scale = 0;
    std::vector<Decoration> decorations;
    // Texture patch: row-major ABGR pixels starting at the offsets.
    int32_t width = 0;
    int32_t height = 0;
    int32_t xOffset = 0;
    int32_t yOffset = 0;
    std::vector<uint32_t> colors;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
