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
// DisconnectPacket.h — server tells the client "you have been kicked".
//
// Wire format (MCPE 1.1.x, id 0x05):
//   [1 byte ID 0x05]
//   [Uint8 ] hideDisconnectionScreen (1 = close silently, no reason UI)
//   [String] message                 (varint length + bytes; only when the
//                                     screen is shown)
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <vector>
#include <cstdint>
#include <string>

namespace cursestone::network::protocol {

class CS_API DisconnectPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return DISCONNECT_PACKET;
    }
    // Can be sent before login completes (e.g. protocol mismatch).
    bool canBeSentBeforeLogin() const override {
        return true;
    }

    bool hideDisconnectionScreen = false;
    std::string message;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
