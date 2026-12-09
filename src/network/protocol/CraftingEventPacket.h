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
// CraftingEventPacket — client->server "the player crafted this" (MCPE
// 1.1.x, id 0x36).
//
// Wire format (varints + 1.1.x item slots):
//   [1 byte ID 0x36]
//   [Uint8        ] windowId
//   [Zigzag VarInt] type
//   [UUID         ] recipe uuid — the canonical-hex UUID the server sent
//                  in CraftingDataPacket, read back via readUuid (the
//                  swapped-LE wire form of the 16 recipe-id bytes)
//   [VarUInt] size; [Slot] x size    (input, capped at 128)
//   [VarUInt] size; [Slot] x size    (output, capped at 128)
//
// The server NEVER encodes this packet (encode stays a no-op) — the
// flow closes with ContainerSetContentPacket windowid=0.
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include "item/ItemStack.h"
#include <array>
#include <vector>
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API CraftingEventPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return CRAFTING_EVENT_PACKET;
    }

    static constexpr uint8_t CRAFTING_SMALL = 0;

    uint8_t windowId = 0;
    int32_t type = 0;
    // Recipe uuid in its canonical dashed hex form, as read from the
    // wire (readUuid round-trips the string CraftingDataPacket wrote).
    std::string uuid;
    // The same uuid as the 16 canonical-order bytes — the exact bytes
    // CraftingDataPacket sent; the recipe lookup matches on these.
    std::array<uint8_t, 16> id{};
    std::vector<cursestone::item::ItemStack> input;
    std::vector<cursestone::item::ItemStack> output;

    void encode(std::vector<uint8_t>& out) const override; // no-op (serverbound only)
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
