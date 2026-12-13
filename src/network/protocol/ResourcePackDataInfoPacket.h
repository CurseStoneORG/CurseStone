/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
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
// ResourcePackDataInfoPacket — opens the download leg of the 1.1.x pack
// handshake. Sent for every pack the client asked for via
// ResourcePackClientResponsePacket SEND_PACKS; it describes the archive
// the client is about to reassemble from ResourcePackChunkDataPacket
// slices, and its digest is the client's acceptance check.
//
// Wire format (protocol 110-113):
//   [String]   pack id (manifest uuid)
//   [Int32 LE] max chunk size the slices use
//   [Int32 LE] chunk count
//   [Int64 LE] total archive size
//   [String]   raw SHA-256 digest over the archive bytes
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <string>
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API ResourcePackDataInfoPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return RESOURCE_PACK_DATA_INFO_PACKET;
    }

    std::string packId;
    uint32_t maxChunkSize = 0;
    uint32_t chunkCount = 0;
    uint64_t compressedPackSize = 0;
    std::string sha256;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
