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
// ResourcePacksInfoPacket — announces the server's pack stack right after
// LOGIN_SUCCESS. The 1.1.x client blocks on this packet before it accepts
// any world content, and answers with ResourcePackClientResponsePacket.
//
// Wire format (protocol 110-113):
//   [Bool] mustAccept
//   [Int16 LE] behavior pack entry count, then per entry:
//     [String] pack id, [String] version, [Int64 LE] pack size,
//     [String] encryption key (always empty on this server)
//   [Int16 LE] resource pack entry count, then the same entry layout
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <string>
#include <vector>
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API ResourcePacksInfoPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return RESOURCE_PACKS_INFO_PACKET;
    }

    struct Entry {
        std::string packId;
        std::string version;
        int64_t sizeBytes = 0;
        std::string encryptionKey;
    };

    bool mustAccept = false;
    std::vector<Entry> behaviorPackEntries;
    std::vector<Entry> resourcePackEntries;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
