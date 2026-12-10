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
// GameRulesChangedPacket.cpp — encode/decode. The type word selects the
// value member the reference client reads (1 bool, 2 uint, 3 float).
#include "GameRulesChangedPacket.h"

namespace cursestone::network::protocol {

void GameRulesChangedPacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeVarU32((uint32_t)rules.size());
    for (const Rule& rule : rules) {
        w.writeString(rule.name);
        w.writeVarU32(rule.type);
        switch (rule.type) {
        case 1:
            w.writeU8(rule.boolValue ? 1 : 0);
            break;
        case 2:
            w.writeVarU32(rule.uintValue);
            break;
        default:
            w.writeF32LE(rule.floatValue);
            break;
        }
    }
}

bool GameRulesChangedPacket::decode(const uint8_t* data, size_t len) {
    PacketReader r(data, len);
    uint32_t count = 0;
    if (!r.readVarU32(count))
        return false;
    rules.clear();
    for (uint32_t i = 0; i < count && !r.eof(); ++i) {
        Rule rule;
        if (!r.readString(rule.name) || !r.readVarU32(rule.type))
            return false;
        switch (rule.type) {
        case 1: {
            uint8_t v = 0;
            if (!r.readU8(v))
                return false;
            rule.boolValue = v != 0;
            break;
        }
        case 2:
            if (!r.readVarU32(rule.uintValue))
                return false;
            break;
        default:
            if (!r.readF32LE(rule.floatValue))
                return false;
            break;
        }
        rules.push_back(std::move(rule));
    }
    return true;
}

} // namespace cursestone::network::protocol
