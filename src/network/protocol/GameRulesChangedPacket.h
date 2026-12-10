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
// GameRulesChangedPacket.h — clientbound. Pushes world game rules the
// client honors locally (commandblocksenabled, dodaylight, ...): each
// entry carries its name, a type word and the typed value.
//
// Wire format (MCPE 1.1.x, id 0x49):
//   [1 byte ID 0x49]
//   [Unsigned VarInt] rule count
//   per rule: [String] name, [Unsigned VarInt] type (1 bool, 2 uint,
//             3 float), typed value
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <string>
#include <vector>
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API GameRulesChangedPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return GAME_RULES_CHANGED_PACKET;
    }

    // One game rule of the type word the wire carries.
    struct Rule {
        std::string name;
        // 1 = bool, 2 = unsigned int, 3 = float.
        uint32_t type = 1;
        // The value union: boolValue for type 1, uintValue for type 2 and
        // floatValue for type 3; the unused members stay default.
        bool boolValue = false;
        uint32_t uintValue = 0;
        float floatValue = 0.0f;
    };

    std::vector<Rule> rules;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
