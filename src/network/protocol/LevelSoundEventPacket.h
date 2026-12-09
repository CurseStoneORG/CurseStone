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
// LevelSoundEventPacket — the 1.1.x sound channel. Clients emit it for
// every sound they trigger; the server relays each event to the other
// viewers of the same block so nearby players hear it too.
//
// Wire format (protocol 110-113):
//   [Byte] sound id
//   [F32LE x3] position
//   [VarInt] extra data (-1 = none)
//   [VarInt] pitch (1 = default)
//   [Bool] baby sound
//   [Bool] relative volume disabled
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API LevelSoundEventPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return LEVEL_SOUND_EVENT_PACKET;
    }

    uint8_t sound = 0;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    int32_t extraData = -1;
    int32_t pitch = 1;
    bool babySound = false;
    bool relativeVolumeDisabled = false;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
