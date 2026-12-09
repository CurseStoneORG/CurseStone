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
// UpdateAttributesPacket — clientbound. Synchronizes entity attributes
// (health, hunger...) so the client renders the HUD bars.
//
// Wire format (protocol 113):
//   [zigzag varint]   eid
//   [unsigned varint] entry count
//   per entry:
//     [F32 LE]  min
//     [F32 LE]  max
//     [F32 LE]  value
//     [F32 LE]  defaultValue
//     [String]  name (varint length + bytes)
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <string>
#include <vector>
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API UpdateAttributesPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return UPDATE_ATTRIBUTES_PACKET;
    }

    struct Entry {
        float min = 0.0f;
        float max = 0.0f;
        float value = 0.0f;
        // Serialized on the 113 wire after `value`. Builders that leave
        // this at the 0.0f struct default send a 0 default to the client.
        float defaultValue = 0.0f;
        std::string name;
    };

    // EntityUniqueID — zigzag varint on the 113 wire.
    uint64_t eid = 0;
    std::vector<Entry> entries;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
