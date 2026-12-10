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
// SetEntityLinkPacket.h — clientbound. Mounts, unmounts or re-links a
// riding pair: from is the carrying entity, to the passenger, and the
// type byte selects remove / ride / passenger (the passenger kind keeps
// the rider's own controls).
//
// Wire format (MCPE 1.1.x, id 0x29):
//   [1 byte ID 0x29]
//   [VarInt] from (carrier entity id)
//   [VarInt] to (passenger entity id)
//   [Byte]   link type
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API SetEntityLinkPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return SET_ENTITY_LINK_PACKET;
    }

    static constexpr uint8_t TYPE_REMOVE = 0;
    static constexpr uint8_t TYPE_RIDE = 1;
    static constexpr uint8_t TYPE_PASSENGER = 2;

    int64_t from = 0;
    int64_t to = 0;
    uint8_t type = TYPE_REMOVE;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
