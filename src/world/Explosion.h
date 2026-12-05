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
#pragma once
#include "cursestone/CsExport.h"
#include "math/Vector3.h"
#include "world/Position.h"
#include <vector>
#include <cstdint>
namespace cursestone::world {

/// @brief The reference-shaped blast (world/Explosion of the era server):
///        rays over the source cube shell collect the affected blocks by
///        blast resistance, then the blast removes them, spills a yield
///        share as items, damages and shoves nearby players and mob
///        records, and streams the client blast as one ExplodePacket.
class CS_API Explosion {
  public:
    /// @param pos The blast center (the detonating body's position).
    /// @param power The blast radius in blocks (vanilla TNT = 4, creeper = 3).
    /// @param breaksBlocks False keeps the damage, knockback and client
    ///        blast while leaving every block intact (the reference
    ///        ExplosionPrimeEvent block-breaking gate).
    /// @param fromEntity True damages with the ENTITY_EXPLOSION cause
    ///        (TNT, creeper); false uses BLOCK_EXPLOSION (bed in the Nether).
    Explosion(Position pos, float power, bool breaksBlocks = true,
              bool fromEntity = true)
        : pos_(pos), power_(power), breaks_blocks_(breaksBlocks),
          from_entity_(fromEntity) {
    }
    /// @brief Computes and applies the whole blast.
    /// @return The count of blocks destroyed.
    int explode();
    float power() const {
        return power_;
    }
    const Position& position() const {
        return pos_;
    }

  private:
    Position pos_;
    float power_;
    bool breaks_blocks_;
    bool from_entity_;
};
} // namespace
