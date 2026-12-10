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
// ResourcePackChunkDataPacket.h — clientbound. Streams one chunk of a
// resource pack blob after the client asked for it: the chunk index and
// the byte offset the client reassembles the file from.
//
// Wire format (MCPE 1.1.x, id 0x54):
//   [1 byte ID 0x54]
//   [String]   packId (with its uuid#version suffix)
//   [Int32 LE] chunkIndex
//   [Int64 LE] progress (byte offset of this chunk)
//   [Int32 LE] data length, then the chunk bytes
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <string>
#include <vector>
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API ResourcePackChunkDataPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return RESOURCE_PACK_CHUNK_DATA_PACKET;
    }

    std::string packId;
    uint32_t chunkIndex = 0;
    int64_t progress = 0;
    std::vector<uint8_t> data;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* body, size_t len) override;
};

} // namespace cursestone::network::protocol
