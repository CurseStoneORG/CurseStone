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
// ResourcePackClientResponsePacket — client→server acknowledgement inside
// the 1.1.x resource pack handshake. HAVE_ALL_PACKS (3) asks the server to
// send the pack stack; COMPLETED (4) releases the play sequence.
//
// Wire format (protocol 110-113):
//   [Byte] status (1 refused, 2 send packs, 3 have all packs, 4 completed)
//   [Int16 LE] requested pack entry count, then per entry [String] pack id
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <string>
#include <vector>
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API ResourcePackClientResponsePacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return RESOURCE_PACK_CLIENT_RESPONSE_PACKET;
    }

    static constexpr uint8_t STATUS_REFUSED = 1;
    static constexpr uint8_t STATUS_SEND_PACKS = 2;
    static constexpr uint8_t STATUS_HAVE_ALL_PACKS = 3;
    static constexpr uint8_t STATUS_COMPLETED = 4;

    uint8_t status = STATUS_REFUSED;
    std::vector<std::string> packEntries;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
