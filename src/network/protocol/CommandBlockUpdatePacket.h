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
// CommandBlockUpdatePacket.h — the command-block edit dialog. The client
// sends its edits in this packet and the server answers with the state
// it accepted: an isBlock flag selects the block form (position, mode,
// redstone and conditional flags plus the minecart entity id) over the
// minecart form.
//
// Wire format (MCPE 1.1.x, id 0x50):
//   [1 byte ID 0x50]
//   [Bool]                isBlock
//   block form: [VarInt x2 + UVarInt] block position, [Unsigned VarInt]
//               commandBlockMode, [Bool] isRedstoneMode, [Bool]
//               isConditional, [VarInt] minecartEid
//   [String]              command
//   [String]              lastOutput
//   [String]              name
//   [Bool]                shouldTrackOutput
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <string>
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API CommandBlockUpdatePacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return COMMAND_BLOCK_UPDATE_PACKET;
    }

    // True = a command block at a position, false = a minecart carrier.
    bool isBlock = true;
    int32_t x = 0, y = 0, z = 0;
    uint32_t commandBlockMode = 0;
    bool isRedstoneMode = false;
    bool isConditional = false;
    int64_t minecartEid = 0;
    std::string command;
    std::string lastOutput;
    std::string name;
    bool shouldTrackOutput = false;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
