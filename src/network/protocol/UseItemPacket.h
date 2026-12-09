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
// UseItemPacket.h — client→server block placement / item use.
//
// Wire format (MCPE 1.1.x, id 0x23) — varints + little-endian floats:
//   [1 byte ID 0x23]
//   [BlockCoords   ] x, y, z   block being clicked (zigzag x, unsigned y,
//                              zigzag z)
//   [Unsigned VarInt] blockId  block the client thinks is at the target
//   [Zigzag VarInt ] face      (0=bottom, 1=top, 2=north, 3=south, 4=west,
//                              5=east)
//   [Float32 LE    ] fx        cursor hit vector
//   [Float32 LE    ] fy
//   [Float32 LE    ] fz
//   [Float32 LE    ] posX      player position
//   [Float32 LE    ] posY
//   [Float32 LE    ] posZ
//   [Zigzag VarInt ] slot      inventory slot index of the used item
//   [Slot          ] item      1.1.x item stack (see readItemSlot)
//
// The 1.1.x Slot: zigzag-varint id (<=0 = empty, nothing else follows),
// zigzag-varint ((damage << 8) | count), LE u16 nbt length + nbt, then
// the canPlaceOn / canDestroy string lists.
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <vector>
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API UseItemPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return USE_ITEM_PACKET;
    }

    int32_t x = 0, y = 0, z = 0;
    // Block id the client reports at the clicked position (new on 1.1.x).
    uint32_t blockId = 0;
    uint8_t face = 0;
    float fx = 0, fy = 0, fz = 0;
    float posX = 0, posY = 0, posZ = 0;
    int32_t slot = 0;
    // Decoded item slot. id 0 = empty hand.
    int16_t itemId = 0;
    uint8_t itemCount = 0;
    int16_t itemDamage = 0;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
