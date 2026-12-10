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
// BossEventPacket.h — boss-bar control for the entity the client holds
// under @p eid. TYPE_SHOW draws the bar with a title and a health
// fraction, TYPE_HEALTH_PERCENT moves it, TYPE_TITLE renames it and
// TYPE_HIDE removes it; the client answers a shown bar with
// TYPE_REGISTER_PLAYER and its removal with TYPE_UNREGISTER_PLAYER,
// both carrying the player's own entity id.
//
// Wire format (MCPE 1.1.x, id 0x4c):
//   [1 byte ID 0x4c]
//   [VarInt]           eid
//   [Unsigned VarInt]  type
//   type 1/3: [VarInt] playerEid
//   type 0:   [String] title, [Float32 LE] healthPercent,
//             [UInt16 LE] unknownShort, [Unsigned VarInt] color,
//             [Unsigned VarInt] overlay
//   type 4:   [Float32 LE] healthPercent
//   type 5:   [String] title
//   type 6:   [UInt16 LE] unknownShort, [Unsigned VarInt] color,
//             [Unsigned VarInt] overlay
//   type 7:   [Unsigned VarInt] color, [Unsigned VarInt] overlay
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <string>
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API BossEventPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return BOSS_EVENT_PACKET;
    }

    static constexpr uint32_t TYPE_SHOW = 0;
    static constexpr uint32_t TYPE_REGISTER_PLAYER = 1;
    static constexpr uint32_t TYPE_HIDE = 2;
    static constexpr uint32_t TYPE_UNREGISTER_PLAYER = 3;
    static constexpr uint32_t TYPE_HEALTH_PERCENT = 4;
    static constexpr uint32_t TYPE_TITLE = 5;
    static constexpr uint32_t TYPE_UNKNOWN_6 = 6;
    static constexpr uint32_t TYPE_TEXTURE = 7;

    // Boss entity the bar is bound to.
    int64_t eid = 0;
    uint32_t type = TYPE_SHOW;
    // TYPE_REGISTER_PLAYER / TYPE_UNREGISTER_PLAYER payload.
    int64_t playerEid = 0;
    // TYPE_SHOW payload.
    std::string title;
    float healthPercent = 0.0f;
    uint16_t unknownShort = 0;
    // TYPE_UNKNOWN_6 / TYPE_TEXTURE payload.
    uint32_t color = 0;
    uint32_t overlay = 0;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
