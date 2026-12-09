/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| |   | | | | '__/ __|/ _ \`--. \ __/ _ \| '_ \ / _ \
| \__/\ |_| | |  \__ \  __/\__/ / || (_) | | | |  __/
 \____/\__,_|_|  |___/\___\____/ \__\___/|_| |_|\___|

 * CurseStone | Open Source server Software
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
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <vector>
#include <cstdint>

namespace cursestone::network::protocol {

/// @brief Dimension change (MCPE 1.1.x).
///
/// Sent right before moving a player into a world of another dimension
/// (0 Overworld, 1 Nether, 2 End). The client shows its dimension loading
/// screen and leaves it once the new chunks and the final position
/// arrive. Body layout:
///
///   [Zigzag VarInt] dimension
///   [Float32 LE   ] x
///   [Float32 LE   ] y
///   [Float32 LE   ] z
///   [Uint8        ] respawn (1 = leave the loading screen on arrival)
class CS_API ChangeDimensionPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return CHANGE_DIMENSION_PACKET;
    }

    static constexpr int DIMENSION_OVERWORLD = 0;
    static constexpr int DIMENSION_NETHER = 1;
    static constexpr int DIMENSION_END = 2;

    int32_t dimension = 0; ///< 0 Overworld, 1 Nether, 2 End
    float x = 0.0f;        ///< destination X
    float y = 0.0f;        ///< destination Y
    float z = 0.0f;        ///< destination Z
    bool respawn = false;  ///< 1 = client leaves the loading screen on arrival

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
