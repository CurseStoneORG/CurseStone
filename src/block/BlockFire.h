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
// BlockFire.h — Ported from block/Fire (the reference server)
//
// Implements:
//   - Light level 15
//   - canBeReplaced / canWalkThrough / hardness 0
//   - Entity damage (onEntityCollide)
//   - Scheduled-tick spread (scheduleUpdate / onScheduledUpdate)
//   - Eternal fire on Netherrack
//   - Rain extinguishing, age > 3 without solid ground, etc.
//
// Differences from the original (adapted to CurseStone's C++ layout):
//   - scheduleUpdate() uses ServerScheduler::scheduleSync() instead of
//     the reference server's internal queue.
//   - World does not expose getBlockData() yet; accessed via chunks()
//     directly.
//   - fireSpreadEnabled() and netherEnabled() are new Server.h methods.
//   - Obsidian portal detection belongs to ItemFlintSteel.
#pragma once
#include "cursestone/CsExport.h"
#include "BlockTransparent.h"
#include "BlockIds.h"
#include <cstdint>
#include <string>

namespace cursestone {
namespace world {
class CS_API World;
}
namespace entity {
class CS_API Entity;
}
}

namespace cursestone::block {

class CS_API BlockFire : public BlockTransparent {
  public:
    // ---- Identity ----
    uint8_t id() const override {
        return FIRE;
    }
    std::string name() const override {
        return "Fire Block";
    }

    // ---- Physical / render properties ----
    bool isSolid() const override {
        return false;
    }
    bool isTransparent() const override {
        return true;
    }
    bool canBeReplaced() const override {
        return true;
    } // The reference server: return true
    bool canWalkThrough() const override {
        return true;
    }
    float getHardness() const override {
        return 0.0f;
    }
    uint8_t getLightLevel() const override {
        return 15;
    } // The reference server: return 15

    // ---- Entity interaction ----
    // Calls the entity-tick loop for each entity overlapping this block.
    // Mirrors the reference server Fire::onEntityCollide(entity)
    static void onEntityCollide(world::World* world, int32_t bx, int32_t by, int32_t bz,
                                entity::Entity* entity);

    // ---- Scheduled tick ----
    // Queues the next spread/extinguish update for (x,y,z).
    // delay = TICK_RATE + rand(0..10) — identical to the reference scheduleUpdate.
    static void scheduleUpdate(world::World* world, int32_t x, int32_t y, int32_t z);

    // Spread + extinguish logic, called by FireUpdateTask::onRun().
    // Mirrors the reference server Fire::onUpdate(BLOCK_UPDATE_SCHEDULED)
    static void onScheduledUpdate(world::World* world, int32_t x, int32_t y, int32_t z);

    static constexpr int TICK_RATE = 30; // ticks (= 1.5 s at 20 TPS)

    // ---- Flammability tables (the reference server verbatim) ----
    // Return 0 if the block is not flammable.
    static int getBurnAbility(uint8_t blockId); // chance of being consumed
    static int getBurnChance(uint8_t blockId);  // chance of spreading

    // ---- Geometry helpers ----
    static bool isTopFacingSurfaceSolid(world::World* world, int32_t x, int32_t y, int32_t z);
    static bool canNeighborBurn(world::World* world, int32_t x, int32_t y, int32_t z);

  private:
    static void tryToCatchBlockOnFire(world::World* world, int32_t tx, int32_t ty, int32_t tz,
                                      int bound, int damage);

    static int getChanceOfNeighborsEncouragingFire(world::World* world, int32_t x, int32_t y,
                                                   int32_t z);
};

} // namespace cursestone::block
