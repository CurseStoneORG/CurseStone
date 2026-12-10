/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| |   | | | | '__/ __|/ _ \`--. \ __/ _ \| '_ \ / _ \
| \__/\ |_| |  \__ \  __/\__/ / || (_) | | | |  __/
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
// SetTitlePacket.h — clientbound. Drives the 1.1.x on-screen title
// layers: the big title, the subtitle, the action bar, the fade
// durations, and the clear/reset of every layer. One packet per layer
// update; the durations packet rides before the text packets (the
// reference Player::addTitle order).
//
// Wire format (MCPE 1.1.x, id 0x59):
//   [1 byte ID 0x59]
//   [Zigzag VarInt] type
//   [String]        title (varint length + bytes)
//   [Zigzag VarInt] fadeInDuration  (ticks)
//   [Zigzag VarInt] duration        (ticks)
//   [Zigzag VarInt] fadeOutDuration (ticks)
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <string>
#include <vector>
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API SetTitlePacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return SET_TITLE_PACKET;
    }

    // Title layer selectors (the era reference SetTitlePacket::TYPE_*).
    static constexpr int32_t TYPE_CLEAR = 0;      // hide every layer
    static constexpr int32_t TYPE_RESET = 1;      // hide + reset durations
    static constexpr int32_t TYPE_TITLE = 2;      // big title text
    static constexpr int32_t TYPE_SUB_TITLE = 3;  // subtitle under the title
    static constexpr int32_t TYPE_ACTION_BAR = 4; // small text above the hotbar
    static constexpr int32_t TYPE_TIMES = 5;      // set the fade durations

    int32_t type = TYPE_TITLE;
    std::string title;
    int32_t fadeInDuration = 0;
    int32_t duration = 0;
    int32_t fadeOutDuration = 0;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
