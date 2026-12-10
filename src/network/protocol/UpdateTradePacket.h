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
// UpdateTradePacket.h — clientbound. Opens and refreshes the villager
// trade window: window ids, the trader/player entity pair, the display
// name and the raw trade offers NBT blob.
//
// Wire format (MCPE 1.1.x, id 0x51):
//   [1 byte ID 0x51]
//   [Byte]      windowId
//   [Byte]      windowType
//   [VarInt]    varint1 (offer size placeholder)
//   [VarInt]    varint2 (trade state placeholder)
//   [Bool]      isWilling
//   [VarInt]    traderEid
//   [VarInt]    playerEid
//   [String]    displayName
//   [raw bytes] offers NBT
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <string>
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API UpdateTradePacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return UPDATE_TRADE_PACKET;
    }

    uint8_t windowId = 0;
    uint8_t windowType = 0;
    int32_t varint1 = 0;
    int32_t varint2 = 0;
    bool isWilling = false;
    int64_t traderEid = 0;
    int64_t playerEid = 0;
    std::string displayName;
    // Raw NBT trade offers payload (already encoded by the caller).
    std::string offers;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
