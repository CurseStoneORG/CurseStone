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
// TextPacket.h — chat / popup / tip / system message.
//
// Wire format (MCPE 1.1.x, id 0x09) — every string is an unsigned-varint
// length prefix + bytes, no fixed-width fields:
//   [1 byte ID 0x09]
//   [Uint8] type
//   if (type == CHAT, POPUP or WHISPER): [String] source
//   if (type != TRANSLATION):            [String] message
//   if (type == TRANSLATION):            [String] message, [VarUInt] count,
//                                        [String]*count parameters
//
// Type constants (mirror the reference server):
//   TYPE_RAW        = 0
//   TYPE_CHAT       = 1   (requires `source`)
//   TYPE_TRANSLATION= 2
//   TYPE_POPUP      = 3  (requires `source`)
//   TYPE_TIP        = 4
//   TYPE_SYSTEM     = 5
//   TYPE_WHISPER    = 6  (requires `source`)
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <vector>
#include <cstdint>
#include <string>

namespace cursestone::network::protocol {

class CS_API TextPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return TEXT_PACKET;
    }

    static constexpr uint8_t TYPE_RAW = 0;
    static constexpr uint8_t TYPE_CHAT = 1;
    static constexpr uint8_t TYPE_TRANSLATION = 2;
    static constexpr uint8_t TYPE_POPUP = 3;
    static constexpr uint8_t TYPE_TIP = 4;
    static constexpr uint8_t TYPE_SYSTEM = 5;
    static constexpr uint8_t TYPE_WHISPER = 6;

    // Colors a translated line WITHOUT touching the key: the client only
    // resolves a key that arrives exactly as-is, so a color prefix in front of
    // it makes it draw the raw key. The vanilla templates (multiplayer.player.*,
    // commands.generic.*) start with their first %s, so a color code at the
    // front of the first parameter colors the whole line. Returns false when
    // there is no parameter to carry the color.
    static bool colorFirstParam(std::vector<std::string>& params, const std::string& prefix) {
        if (prefix.empty() || params.empty())
            return false;
        params[0] = prefix + params[0];
        return true;
    }

    uint8_t type = TYPE_RAW;
    std::string source; // CHAT/POPUP only
    std::string message;
    std::vector<std::string> parameters; // TRANSLATION only

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
