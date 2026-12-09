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
// CommandStepPacket — how a 1.1.x client executes a command once the
// AvailableCommandsPacket registry has been delivered. The command name
// plus the raw typed arguments (JSON) are routed to the dispatcher.
//
// Wire format (protocol 110-113):
//   [String] command name (no leading slash)
//   [String] overload name
//   [UnsignedVarInt] step count
//   [UnsignedVarInt] current step
//   [Bool] done
//   [UnsignedVarLong] client id
//   [String] input JSON
//   [String] output JSON
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <string>
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API CommandStepPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return COMMAND_STEP_PACKET;
    }

    std::string command;
    std::string overload;
    uint32_t step = 0;
    uint32_t currentStep = 0;
    bool done = false;
    uint64_t clientId = 0;
    std::string inputJson;
    std::string outputJson;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
