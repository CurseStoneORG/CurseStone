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
// EntityFallPacket.h — the client's fall report for its own body: the
// accumulated fall distance and whether the client considers the fall
// over. The server folds it into its own fall-distance accounting.
//
// Wire format (MCPE 1.1.x, id 0x25):
//   [1 byte ID 0x25]
//   [VarInt]        entityRuntimeId
//   [Float32 LE]    fallDistance
//   [Bool]          fallCompleted
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API EntityFallPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return ENTITY_FALL_PACKET;
    }

    int64_t entityRuntimeId = 0;
    float fallDistance = 0.0f;
    bool fallCompleted = false;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
