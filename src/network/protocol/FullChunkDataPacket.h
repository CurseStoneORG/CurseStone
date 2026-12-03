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
// FullChunkDataPacket.h — send a fully-serialized chunk to the client.
//
// Wire format (protocol 84) — the reference server FullChunkDataPacket::encode:
//   [1 byte ID 0x34]
//   [Int32 BE] chunkX
//   [Int32 BE] chunkZ
//   [Uint8]   order   (0 = ORDER_COLUMNS, 1 = ORDER_LAYERED)
//   [Int32 BE] data length
//   [N bytes ] data   (chunk payload serialized by mcp_chunk_network_serialize)
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <vector>
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API FullChunkDataPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return FULL_CHUNK_DATA_PACKET;
    }

    static constexpr uint8_t ORDER_COLUMNS = 0;
    static constexpr uint8_t ORDER_LAYERED = 1;

    int32_t chunkX = 0;
    int32_t chunkZ = 0;
    uint8_t order = ORDER_COLUMNS;
    std::vector<uint8_t> data;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
