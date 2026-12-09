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
// ContainerSetSlotPacket — client→server item move in an inventory.
//
// Wire format (MCPE 1.1.x, id 0x32) — varints + 1.1.x item slot:
//   [1 byte ID 0x32]
//   [Uint8        ] windowid    0=main, 0x78=armor, 0x79=creative,
//                               0x7a=hotbar
//   [Zigzag VarInt] slot        slot index in the inventory
//   [Zigzag VarInt] hotbarSlot  destination hotbar slot (creative only)
//   [Slot         ] item        1.1.x item stack (writeItemSlot shape)
//   [Uint8        ] selectSlot  hotbar position the client selected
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

class CS_API ContainerSetSlotPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return CONTAINER_SET_SLOT_PACKET;
    }

    static constexpr uint8_t SPECIAL_INVENTORY = 0x00;
    static constexpr uint8_t SPECIAL_ARMOR = 0x78;
    static constexpr uint8_t SPECIAL_CREATIVE = 0x79;
    static constexpr uint8_t SPECIAL_HOTBAR = 0x7a;

    uint8_t windowid = 0;
    int16_t slot = 0;
    int16_t hotbarSlot = 0;
    int16_t itemId = 0;
    uint8_t itemCount = 0;
    int16_t itemDamage = 0;
    // Raw little-endian NBT compound of the item (custom names live
    // here). Written inside the 1.1.x slot's nbt section; empty = no NBT.
    std::string itemNbt;
    // Hotbar position the client selected (last byte of the 1.1.x body).
    int selectSlot = 0;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
