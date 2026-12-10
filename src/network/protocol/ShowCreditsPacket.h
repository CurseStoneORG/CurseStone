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
// ShowCreditsPacket.h — clientbound. Plays the end credits for the
// entity's player: STATUS_START rolls them, STATUS_END returns the client
// to the world (the respawn position rides the normal respawn packet).
//
// Wire format (MCPE 1.1.x, id 0x4d):
//   [1 byte ID 0x4d]
//   [VarInt]           eid
//   [Unsigned VarInt]  action status
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API ShowCreditsPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return SHOW_CREDITS_PACKET;
    }

    static constexpr uint32_t STATUS_START = 0;
    static constexpr uint32_t STATUS_END = 1;

    // Player entity the credits roll for.
    int64_t eid = 0;
    uint32_t action = STATUS_START;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
