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
// ResourcePackStackPacket — the second leg of the 1.1.x resource pack
// handshake, sent when the client reports it holds every announced pack.
//
// Wire format (protocol 110-113):
//   [Bool] mustAccept
//   [UnsignedVarInt] behavior pack stack count, then per entry:
//     [String] pack id, [String] version
//   [UnsignedVarInt] resource pack stack count, then per entry:
//     [String] pack id, [String] version
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <string>
#include <vector>
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API ResourcePackStackPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return RESOURCE_PACK_STACK_PACKET;
    }

    struct Entry {
        std::string packId;
        std::string version;
    };

    bool mustAccept = false;
    std::vector<Entry> behaviorPackStack;
    std::vector<Entry> resourcePackStack;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
