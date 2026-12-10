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
// PlaySoundPacket.h — clientbound. Plays a NAMED sound on the 1.1.x
// client by its own sound name ("ambient.weather.lightning.impact",
// "mob.wither.break_block", ...) with floating volume and pitch. This is
// the channel the era reference uses for sounds that only exist as
// client-side names and have no LevelEventPacket event id (the lightning
// strike for example).
//
// Wire format (MCPE 1.1.x, id 0x57):
//   [1 byte ID 0x57]
//   [String]           sound, varint length + bytes
//   [Zigzag VarInt x3] position, each coordinate pre-multiplied by 8
//   [Float32 LE]       volume
//   [Float32 LE]       pitch
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <string>
#include <vector>
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API PlaySoundPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return PLAY_SOUND_PACKET;
    }

    // Client sound name, resolved in the client's own sound table.
    std::string sound;
    // World position; it travels pre-multiplied by 8 on the wire.
    float x = 0, y = 0, z = 0;
    float volume = 1.0f;
    float pitch = 1.0f;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
