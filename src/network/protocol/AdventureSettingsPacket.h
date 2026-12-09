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
// AdventureSettingsPacket.h — flight/pvp/world-builder flags.
//
// Wire format (protocol 110-113):
//   [UnsignedVarInt] flags          (bit 0 = worldImmutable, 1 = noPvP,
//                                    2 = noPvM, 3 = noMvP, 5 = autoJump,
//                                    6 = allowFlight, 7 = noClip,
//                                    8 = worldBuilder, 9 = isFlying,
//                                    10 = muted)
//   [UnsignedVarInt] userPermission (0 normal, 1 operator, 2 host, 4 admin)
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <vector>
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API AdventureSettingsPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return ADVENTURE_SETTINGS_PACKET;
    }

    // Flag bits (the 1.1.x reference Player::sendSettings bitmask).
    static constexpr uint32_t FLAG_WORLD_IMMUTABLE = 1u << 0; // adventure
    static constexpr uint32_t FLAG_NO_PVP = 1u << 1;
    static constexpr uint32_t FLAG_NO_PVM = 1u << 2;
    static constexpr uint32_t FLAG_NO_MVP = 1u << 3;
    static constexpr uint32_t FLAG_AUTO_JUMP = 1u << 5;
    static constexpr uint32_t FLAG_ALLOW_FLIGHT = 1u << 6;
    static constexpr uint32_t FLAG_NO_CLIP = 1u << 7; // spectator
    static constexpr uint32_t FLAG_WORLD_BUILDER = 1u << 8;
    static constexpr uint32_t FLAG_IS_FLYING = 1u << 9;
    static constexpr uint32_t FLAG_MUTED = 1u << 10;

    // Permission constants.
    static constexpr int32_t PERMISSION_NORMAL = 0;
    static constexpr int32_t PERMISSION_OPERATOR = 1;
    static constexpr int32_t PERMISSION_HOST = 2;
    static constexpr int32_t PERMISSION_AUTOMATION = 3;
    static constexpr int32_t PERMISSION_ADMIN = 4;

    uint32_t flags = 0;
    uint32_t userPermission = PERMISSION_NORMAL;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
