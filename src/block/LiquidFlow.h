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
// LiquidFlow — 1:1 port of the vanilla MCPE 1.0.0 liquid engine
// (world/level/block/LiquidBlockDynamic + LiquidBlockStatic).
#pragma once
#include "cursestone/CsExport.h"
#include "math/Vector3.h"
#include <cstdint>

namespace cursestone {
namespace world {
class CS_API World;
}
namespace block {

class CS_API LiquidFlow {
  public:
    // Vanilla BlockSource::_blockChanged(UPDATE_ALL): onPlace pass for freshly
    // placed dynamic liquid, then neighborChanged on the six neighbors.
    static void onBlockChanged(world::World* world, int32_t x, int32_t y, int32_t z);

    // Vanilla LiquidBlockDynamic::tick.
    static void onScheduledTick(world::World* world, int32_t x, int32_t y, int32_t z);

    // Vanilla LiquidBlock::onPlace — lava solidifies against water neighbors.
    static void onLiquidPlaced(world::World* world, int32_t x, int32_t y, int32_t z);

    // Vanilla BlockTickingQueue::add for a liquid cell. DYNAMIC liquid cells
    // saved by an older build or left mid-flow re-enter the simulation when
    // their chunk installs (World::processLiquidWakes). Still liquid is
    // generated settled and only re-joins the simulation through a
    // neighbour block change (onBlockChanged).
    static void scheduleTick(world::World* world, int32_t x, int32_t y, int32_t z);

    static bool isLiquidId(uint8_t id);
    static bool isDynamicLiquidId(uint8_t id);
    static bool isStillLiquidId(uint8_t id);
    static bool isWaterId(uint8_t id);
    static bool isLavaId(uint8_t id);
    static bool isWaterBlockingId(uint8_t id);
    static bool isReplaceableId(uint8_t id);
    static int tickDelayFor(world::World* world, uint8_t id);

    // Vanilla BlockLiquid::getFlow: the decay-weighted horizontal direction
    // the current at one liquid column pushes entities toward, read from
    // the column's surface cell (the meta gradient the decay scan uses
    // lives there) with the drop pull toward an open neighbor column.
    // Zero vector for a cell that is not liquid.
    static mcp_vector3_t flowDirection(world::World* world, int32_t x, int32_t y,
                                       int32_t z);
};

} // namespace block
} // namespace cursestone
