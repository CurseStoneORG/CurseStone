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
// AnimatePacket.h — client→server arm swing / animation trigger.
//
// Wire format (protocol 113):
//   [1 byte   ID 0x27]
//   [zigzag varint] action  (1 = swing arm)
//   [zigzag varint] eid
//   rowing actions only (128 = ROW_RIGHT, 129 = ROW_LEFT):
//   [F32 LE]        rowingTime
//
// The client sends this on every arm swing (punching, mining, placing).
// Server-side we broadcast it to nearby players so they see each other's
// arm swings.
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <vector>
#include <cstdint>

namespace cursestone::network::protocol {

// The AnimatePacket action constants.
constexpr uint32_t ANIMATE_ACTION_SWING_ARM = 1;
// STOP_SLEEP = 3 — the 1.1.x name for the leave-bed animation (same value
// the protocol-84 build sent as ANIMATE_ACTION_WAKE_UP).
constexpr uint32_t ANIMATE_ACTION_STOP_SLEEP = 3;
constexpr uint32_t ANIMATE_ACTION_CRITICAL_HIT = 4;
// Rowing actions — the only ones that carry the trailing rowingTime float.
constexpr uint32_t ANIMATE_ACTION_ROW_RIGHT = 128;
constexpr uint32_t ANIMATE_ACTION_ROW_LEFT = 129;
// Legacy name kept for the protocol-84 call sites (same value as
// ANIMATE_ACTION_STOP_SLEEP).
constexpr uint32_t ANIMATE_ACTION_WAKE_UP = 3;

class CS_API AnimatePacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return ANIMATE_PACKET;
    }

    uint32_t action = ANIMATE_ACTION_SWING_ARM;
    int64_t eid = 0;
    // Oar position carried by the rowing actions (128/129) on 1.1.x.
    float rowingTime = 0.0f;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
