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
// ReplaceItemInSlotPacket.h — clientbound. Swaps one slot of a creative
// or recipe-book window for the carried item stack.
//
// Wire format (MCPE 1.1.x, id 0x48):
//   [1 byte ID 0x48]
//   [Slot] item (the 1.1.x slot record)
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <string>
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API ReplaceItemInSlotPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return REPLACE_ITEM_IN_SLOT_PACKET;
    }

    uint16_t itemId = 0;
    uint16_t itemDamage = 0;
    int itemCount = 0;
    // Raw little-endian NBT compound of the item; empty = no NBT.
    std::string itemNbt;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
