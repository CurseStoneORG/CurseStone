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
// ContainerSetContentPacket — server→client full inventory contents.
//
// Wire format (MCPE 1.1.x, id 0x34) — varints + 1.1.x item slots:
//   [1 byte ID 0x34]
//   [Unsigned VarInt] windowid   (0=main, 0x78=armor, 0x79=creative,
//                                 0x7a=hotbar)
//   [Zigzag VarI64  ] targetEid  entity the window belongs to (0 = self)
//   [Unsigned VarInt] count      number of slots
//   [Slot[count]    ] slots      each slot = writeItemSlot shape: zigzag id
//                                 (0 = empty, nothing else), zigzag
//                                 ((damage << 8) | count), LE u16 nbt
//                                 length + nbt, canPlaceOn/canDestroy lists
//   [Unsigned VarInt] hotbarCount (hotbar link count when windowid==0 and
//                                 the hotbar list is non-empty, else 0)
//   [Zigzag VarInt hotbarCount] hotbar link indices (only for windowid==0)
//
// The trailing hotbar count MUST be written even when it is zero (the
// spectator creative case). Forgetting it desyncs the next packet.
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include "item/ItemStack.h"
#include <vector>
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API ContainerSetContentPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return CONTAINER_SET_CONTENT_PACKET;
    }

    // Window IDs (the reference server ContainerSetContentPacket constants).
    static constexpr uint8_t SPECIAL_INVENTORY = 0x00;
    static constexpr uint8_t SPECIAL_ARMOR = 0x78;
    static constexpr uint8_t SPECIAL_CREATIVE = 0x79;
    static constexpr uint8_t SPECIAL_HOTBAR = 0x7a;

    uint8_t windowid = 0;
    // Entity the window belongs to. The 1.1.x client resolves this id to an
    // entity before applying special-window contents; the receiving player's
    // own entity id must ride every special window (0 matches no entity).
    int64_t targetEid = 0;
    std::vector<cursestone::item::ItemStack> slots;
    std::vector<int32_t> hotbar; // only used when windowid == SPECIAL_INVENTORY

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
