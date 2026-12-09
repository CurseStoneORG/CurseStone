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
// MobEffectPacket — adds, modifies, or removes a potion effect on an
// entity. Protocol 113 wire layout:
//   [zigzag varint] eid
//   [Uint8]         eventId (1 add, 2 modify, 3 remove)
//   [zigzag varint] effectId
//   [zigzag varint] amplifier
//   [Uint8]         particles (1 visible, 0 hidden)
//   [zigzag varint] duration in ticks
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API MobEffectPacket : public DataPacket {
  public:
    static constexpr uint8_t EVENT_ADD = 1;
    static constexpr uint8_t EVENT_MODIFY = 2;
    static constexpr uint8_t EVENT_REMOVE = 3;

    uint8_t pid() const override {
        return MOB_EFFECT_PACKET;
    }

    uint64_t eid = 0;
    uint8_t eventId = EVENT_ADD;
    uint8_t effectId = 0;
    uint8_t amplifier = 0;
    bool particles = true;
    int32_t duration = 0;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
