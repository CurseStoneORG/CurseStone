/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| |   | | | | '__/ __|/ _ \`--. \ __/ _ \| '_ \ / _ \
| \__/\ |_| | |  |__ \  __/\__/ / || (_) | | | |  __/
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
#include "Player.h"
#include "item/ItemIds.h"
#include "item/Item.h"
#include "world/World.h"
#include "world/format/Chunk.h"
#include "entity/EntityTypes.h"
#include "network/protocol/UpdateBlockPacket.h"
#include "network/protocol/LevelEventPacket.h"
#include "network/protocol/LevelSoundEventPacket.h"
#include "redstone/RedstoneManager.h"
#include "world/Explosion.h"
#include "Server.h"
#include "item/ItemConstants.h"
#include "item/ItemFlintSteel.h"
#include "block/BlockIds.h"
#include "block/BlockMining.h"
#include "block/BlockOrientation.h"
#include "block/Block.h"
#include "block/LiquidFlow.h"
#include "tile/TileSign.h"
#include "tile/TileChest.h"
#include "tile/TileFurnace.h"
#include "inventory/FurnaceInventory.h"
#include "inventory/PlayerInventory.h"
#include "event/EventManager.h"
#include "event/block/BlockBreakEvent.h"
#include "event/block/BlockPlaceEvent.h"
#include "event/player/PlayerInteractEvent.h"
#include "event/player/PlayerBucketEvent.h"
#include "event/player/PlayerBucketFillEvent.h"
#include "utils/TextColor.h"
#include "utils/MainLogger.hpp"
#include <cmath>
#include <chrono>
#include <utility>

namespace cursestone {

// Checks whether a chunk is within the player's view distance.
bool Player::canSeeBlock(int32_t cx, int32_t cz) const {
    int32_t pcx = (int32_t)std::floor(pos_.x) >> 4;
    int32_t pcz = (int32_t)std::floor(pos_.z) >> 4;
    int32_t vd = cfg_.view_distance;
    if (vd < 1)
        vd = 1;
    int32_t dx = cx - pcx, dz = cz - pcz;
    if (dx < 0)
        dx = -dx;
    if (dz < 0)
        dz = -dz;
    return dx <= vd && dz <= vd;
}

// Formats a byte as hexadecimal.
static std::string hex8(uint8_t v) {
    static const char* d = "0123456789ABCDEF";
    std::string s = "0x";
    s += d[v >> 4];
    s += d[v & 0x0F];
    return s;
}

// Sends a block update to players who can see its chunk.
static void broadcastBlockChange(cursestone::Server* server, world::World* world, int32_t x,
                                 int32_t y, int32_t z, uint8_t blockId, uint8_t blockData) {
    if (!server || !world)
        return;
    auto ubp = std::make_shared<network::protocol::UpdateBlockPacket>();
    ubp->x = x;
    ubp->z = z;
    ubp->y = (uint8_t)y;
    ubp->blockId = blockId;
    ubp->blockData = blockData;
    ubp->flags = network::protocol::UpdateBlockPacket::FLAG_ALL_PRIORITY;
    int32_t cx = x >> 4, cz = z >> 4;
    for (auto& player : server->playersSnapshotRef()) {
        if (!player)
            continue;
        if (player->getWorld() != world)
            continue; // Same world.
        if (!player->canSeeBlock(cx, cz))
            continue;
        player->sendPacket(ubp);
    }
}

// Sends one block update to a single player. This is the packet a
// 0.15 client needs whenever it has already PREDICTED a local change
// that the server refused or rolled back: without it the client keeps
// rendering its own prediction (the ghost block) until rejoin.
static void sendSelfBlockUpdate(Player* p, int32_t x, int32_t y, int32_t z,
                                uint8_t blockId, uint8_t blockData) {
    if (!p)
        return;
    auto ubp = std::make_shared<network::protocol::UpdateBlockPacket>();
    ubp->x = x;
    ubp->z = z;
    ubp->y = (uint8_t)y;
    ubp->blockId = blockId;
    ubp->blockData = blockData;
    ubp->flags = network::protocol::UpdateBlockPacket::FLAG_ALL_PRIORITY;
    p->sendPacket(ubp);
}

static void resyncUseTarget(Player* self, world::World* lvl, int32_t x, int32_t y, int32_t z,
                            uint8_t face) {
    if (!self || !lvl)
        return;
    // Include the clicked block and its adjacent face.
    static const int8_t fx[6] = {0, 0, 0, 0, -1, 1};
    static const int8_t fy[6] = {-1, 1, 0, 0, 0, 0};
    static const int8_t fz[6] = {0, 0, -1, 1, 0, 0};
    const int cells[2][3] = {
        {x, y, z},
        {x + fx[face], y + fy[face], z + fz[face]},
    };
    for (auto& c : cells) {
        int32_t cx = c[0] >> 4, cz = c[2] >> 4;
        if (!lvl->chunks().getChunkIfLoaded(cx, cz))
            continue;
        auto ubp = std::make_shared<network::protocol::UpdateBlockPacket>();
        ubp->x = c[0];
        ubp->z = c[2];
        ubp->y = (uint8_t)c[1];
        ubp->blockId = lvl->getBlockId(c[0], c[1], c[2]);
        ubp->blockData = lvl->getBlockData(c[0], c[1], c[2]);
        ubp->flags = network::protocol::UpdateBlockPacket::FLAG_ALL_PRIORITY;
        self->sendPacket(ubp);
    }
    // Restore the held item after a rejected interaction.
    if (self->getInventory()) {
        self->sendSlot(self->getInventory()->heldSlot());
    }
}

// The collision volume a freshly placed block would fill, in world
// space. Blocks without an entity collision volume (air, liquids,
// plants, torches, rails...) come back empty and never refuse a
// placement, matching the collision cubes movement runs on.
static mcp_aabb_t placementCollisionBox(int x, int y, int z, uint8_t blockId) {
    if (!world::World::entityCollidable(blockId))
        return mcp_aabb_make(0.0, 0.0, 0.0, 0.0, 0.0, 0.0);
    mcp_aabb_t local = mcp_aabb_make(0.0, 0.0, 0.0, 1.0, 1.0, 1.0);
    if (block::Block* def = block::Block::get(blockId)) {
        mcp_aabb_t bb = def->getBoundingBox();
        if (bb.maxX > bb.minX && bb.maxY > bb.minY && bb.maxZ > bb.minZ)
            local = bb;
    }
    return mcp_aabb_make(x + local.minX, y + local.minY, z + local.minZ,
                         x + local.maxX, y + local.maxY, z + local.maxZ);
}

// A placement whose collision volume overlaps the hitbox of an entity
// that blocks building is refused. Players count with their full body
// (0.6 wide, 1.8 tall) — not just the feet cell — so no block can end
// up inside the space a player or mob occupies.
static bool placementOverlapsEntity(world::World* lvl, Server* srv, const mcp_aabb_t& box) {
    if (!(box.maxX > box.minX && box.maxY > box.minY && box.maxZ > box.minZ))
        return false; // No collision volume, nothing to overlap.
    if (!srv)
        return false;
    for (auto& other : srv->playersSnapshotRef()) {
        if (!other || !other->spawned() || other->isClosed())
            continue;
        if (other->getWorld() != lvl)
            continue;
        if (mcp_aabb_intersects(other->getBoundingBox(), box))
            return true;
    }
    return false;
}

// Vanilla item-entity spawn scatter (handheld Entity::drop: a uniform
// direction over the full circle with speed nextFloat() * 0.2 + 0.1, and
// the standard 0.2 upward pop). Container spills use it so every stack
// lands as its own entity instead of stacking in one column.
static void scatterDropMotion(double& mx, double& my, double& mz) {
    auto lcg = []() {
        return (double)std::rand() / (double)RAND_MAX;
    };
    const double angle = lcg() * 2.0 * 3.14159265358979323846;
    const double speed = lcg() * 0.2 + 0.1;
    mx = -std::sin(angle) * speed;
    my = 0.2;
    mz = std::cos(angle) * speed;
}

// Re-streams the chunk(s) holding a chest pair transition to every spawned
// viewer in range. The chest block actor a client binds from a block
// update is a DEFAULT actor, and the BlockEntityDataPacket refresh never
// rebinds the pairx/pairz tags onto it — only the chunk payload binds
// actors with their full spawn compound (the tile suffix both halves ride,
// LevelChunk::deserializeBlockEntities in the era client). A pair formed
// at runtime therefore reaches its clients as one re-sent chunk payload:
// the grid and the paired compounds land as one unit, the same state a
// joining client binds from the suffix, and both halves render as one
// large chest immediately. Breaking the pair re-streams the surviving
// half's chunk the same way so its compound (pair tags dropped) un-renders
// the double chest into two singles.
static void resendChestActorChunks(cursestone::Server* srv, world::World* lvl, int32_t ax,
                                   int32_t az, int32_t bx, int32_t bz, bool both) {
    if (!srv || !lvl)
        return;
    const std::pair<int32_t, int32_t> first(ax >> 4, az >> 4);
    const std::pair<int32_t, int32_t> second(bx >> 4, bz >> 4);
    const bool two = both && first != second;
    for (auto& viewer : srv->playersSnapshotRef()) {
        if (!viewer || viewer->isPendingRemoval() || !viewer->spawned())
            continue;
        if (viewer->getWorld() != lvl)
            continue;
        if (!viewer->canSeeBlock(first.first, first.second))
            continue;
        viewer->sendChunk(first.first, first.second);
        if (two && viewer->canSeeBlock(second.first, second.second))
            viewer->sendChunk(second.first, second.second);
    }
}

void Player::handleBlockBreak(int x, int y, int z) {
    if (!spawned_.load(std::memory_order_relaxed))
        return;
    auto* lvl = getWorld();
    if (!lvl)
        return;

    // Reject invalid world heights.
    if (y < 0 || y >= 256)
        return;

    // Get the chunk containing this block. Use the loaded-chunk lookup:
    // getChunk() here would synchronously generate (and later save) chunks
    // at any attacker-chosen coordinate from a RemoveBlockPacket.
    int32_t cx = x >> 4;
    int32_t cz = z >> 4;
    mcp_chunk_t* ch = lvl->chunks().getChunkIfLoaded(cx, cz);
    if (!ch)
        return;

    int localX = x & 15;
    int localZ = z & 15;
    uint8_t blockId = mcp_chunk_get_block_id(ch, localX, y, localZ);
    uint8_t blockData = mcp_chunk_get_block_data(ch, localX, y, localZ);

    // Bedrock cannot be broken.
    if (blockId == 7)
        return;
    // Resync air blocks to prevent client-side ghost blocks.
    if (blockId == 0) {
        auto ghost = std::make_shared<network::protocol::UpdateBlockPacket>();
        ghost->x = x;
        ghost->z = z;
        ghost->y = (uint8_t)y;
        ghost->blockId = 0;
        ghost->blockData = 0;
        ghost->flags = network::protocol::UpdateBlockPacket::FLAG_ALL_PRIORITY;
        if (srv_) {
            for (auto& other : srv_->playersSnapshotRef()) {
                if (!other)
                    continue;
                if (other->getWorld() != lvl)
                    continue;
                if (!other->canSeeBlock(cx, cz))
                    continue;
                if (!other->spawned())
                    continue;
                other->sendPacket(ghost);
            }
        }
        return;
    }

    // Vanilla mining rules: creative mode breaks free; survival must
    // have spent the vanilla break time on THIS block (tracked from the
    // client's ACTION_START_BREAK) before the removal is accepted. The
    // 0.15 client computes its own progress, the server only validates
    // it — with a tolerance for packet/loopback jitter — and restores
    // the real block when a removal arrives too fast.
    const bool creative = (cfg_.gamemode & 1) != 0;
    item::ItemStack held{};
    if (inv_)
        held = inv_->getHeldItem();
    // Did the client announce this removal with ACTION_START_BREAK on this
    // cell? The touch-device creative tap reports an instant break with
    // the RemoveBlockPacket ALONE — nothing else on this path would fire
    // the left-hand interact for it.
    const bool announced =
        mining_tracked_ && mining_x_ == x && mining_y_ == y && mining_z_ == z;
    if (!creative) {
        // Era mining-speed effects, measured in the binary
        // (Player::getDestroySpeed @ 0x00c11eb8): haste multiplies the
        // tool speed by 1 + 0.2*(amp+1) and mining fatigue by
        // pow(0.3, amp+1). The client computes its progress with those
        // same factors, so the vanilla break seconds here must carry
        // them too — without the haste factor a hasted client's valid
        // removals arrive "too fast" and get refused.
        float speed_factor = 1.0f;
        if (const entity::Effect* haste = getEffect(entity::EFF_HASTE))
            speed_factor *= 1.0f + 0.2f * (haste->amplifier() + 1);
        if (const entity::Effect* fatigue = getEffect(entity::EFF_MINING_FATIGUE))
            speed_factor *= std::pow(0.3f, fatigue->amplifier() + 1);
        const float secs = block::breakSeconds((uint8_t)blockId, held) / speed_factor;
        if (secs >= 0.5f) {
            int64_t now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                                 std::chrono::steady_clock::now().time_since_epoch())
                                 .count();
            mining_tracked_ = false;
            const int64_t elapsed = announced ? now_ms - mining_start_ms_ : 0;
            if (!announced || elapsed < (int64_t)(secs * 1000.0f * 0.65f)) {
                // Refuse: hand the breaker the real block back and leave
                // the world untouched.
                sendSelfBlockUpdate(this, x, y, z, blockId, blockData);
                if (srv_ && srv_->debugMode()) {
                    utils::MainLogger::get().info(
                        "[BLOCK] refused too-fast break of id=" + std::to_string(blockId) +
                        " at " + std::to_string(x) + "," + std::to_string(y) + "," +
                        std::to_string(z) + " (held " + std::to_string(elapsed) +
                        "ms, vanilla " + std::to_string((int)(secs * 1000.0f)) + "ms)");
                }
                return;
            }
        }
    }

    // Left-hand interact for removals the client never announced: on touch
    // devices a creative tap arrives as a bare RemoveBlockPacket, so
    // without this the wand-style plugins never saw the tap at all (pos1
    // stayed unset on phones while pos2 — riding UseItemPacket — worked).
    // A cancelled event swallows the break entirely; the client has
    // already predicted it locally, so hand the real block back.
    if (!announced) {
        auto ev = event::EventManager::get().fire<event::player::PlayerInteractEvent>(
            this, event::player::PlayerInteractEvent::LEFT_CLICK_BLOCK, x, y, z, -1, held);
        if (ev.isCancelled()) {
            sendSelfBlockUpdate(this, x, y, z, blockId, blockData);
            return;
        }
    }

    // Allow plugins to cancel block breaking.
    {
        auto ev = event::EventManager::get().fire<event::block::BlockBreakEvent>(
            this, math::Vector3{(double)x, (double)y, (double)z}, (int)blockId);
        if (ev.isCancelled()) {
            // The client has already predicted the break locally; hand
            // the real block back or it keeps rendering the ghost.
            sendSelfBlockUpdate(this, x, y, z, blockId, blockData);
            return;
        }
    }

    int pairX = 0, pairY = 0, pairZ = 0;
    bool hasPair = false;
    uint16_t forcedDropId = 0, forcedDropMeta = 0;
    {
        static const int8_t bedDirX[4] = {0, -1, 0, 1}; // South, west, north, east.
        static const int8_t bedDirZ[4] = {1, 0, -1, 0};
        switch (blockId) {
        case block::WOODEN_DOOR:
        case block::IRON_DOOR: {
            forcedDropId =
                (uint16_t)((blockId == block::WOODEN_DOOR) ? item::WOODEN_DOOR // Door item.
                                                           : item::IRON_DOOR); // Iron door item.
            forcedDropMeta = 0;
            bool isTop = (blockData & 0x08) != 0;
            pairX = x;
            pairZ = z;
            pairY = isTop ? (y - 1) : (y + 1);
            hasPair = (pairY >= 0 && pairY < 256);
            break;
        }
        case block::BED_BLOCK: {
            forcedDropId = (uint16_t)item::BED; // Bed item.
            forcedDropMeta = 0;
            bool isHead = (blockData & 0x08) != 0;
            uint8_t dir = blockData & 0x03;
            pairX = x + (isHead ? -bedDirX[dir] : bedDirX[dir]);
            pairZ = z + (isHead ? -bedDirZ[dir] : bedDirZ[dir]);
            pairY = y;
            hasPair = true;
            // Wake players sleeping in this bed.
            Player::wakeSleepersOnBed(srv_, lvl, x, y, z);
            // A broken bed can no longer be a respawn point: every player
            // whose spawn was this bed falls back to the world spawn.
            Player::clearSpawnsOnBed(srv_, lvl, x, y, z);
            break;
        }
        default:
            break;
        }
    }

    // Replace the block with air.
    mcp_chunk_set_block_full(ch, localX, y, localZ, 0, 0);
    mcp_chunk_recalculate_height_map(ch);
    ch->dirty = true;

    // Remove associated block entities to prevent stale data. A broken
    // chest first releases its vanilla pairing and hands out its OWN 27
    // slots as item entities — the paired half keeps its items (no
    // duplication), and every open GUI on the pair is closed.
    if (blockId == block::CHEST) {
        auto chestTile = std::dynamic_pointer_cast<tile::TileChest>(lvl->getTile(x, y, z));
        if (chestTile) {
            auto chestPair = chestTile->pairTile(lvl);
            if (srv_) {
                for (auto& viewer : srv_->playersSnapshotRef()) {
                    if (!viewer)
                        continue;
                    if (viewer->open_chest_ == chestTile ||
                        (chestPair && viewer->open_chest_ == chestPair)) {
                        viewer->closeOpenChest();
                    }
                }
            }
            // Vanilla ContainerBlock::breakBlock — the container's slots
            // spill as item entities in EVERY game mode. Creative only
            // suppresses the block item itself (the generic drop at the
            // end of this handler), never the contents.
            auto contents = chestTile->inventory()->getContents();
            for (const auto& entry : contents) {
                const auto& stack = entry.second;
                if (stack.isEmpty())
                    continue;
                double mx, my, mz;
                scatterDropMotion(mx, my, mz);
                dropItem(x + 0.5, y + 0.5, z + 0.5, stack.id, (uint8_t)stack.count,
                         stack.meta, mx, my, mz, 10, stack.nbt);
            }
            if (chestPair) {
                chestPair->clearPair();
            }
            chestTile->clearPair();
            lvl->removeTile(x, y, z);
            // The registry tile is gone; drop the chunk's stored blob too
            // so the next hydration pass cannot resurrect the chest (and
            // heal its block back) from a save the break never reached.
            lvl->dropResidentTileBlob(x, y, z);
            if (chestPair) {
                // Re-stream the surviving half's chunk (see
                // resendChestActorChunks): the pair tags only rebind from
                // the chunk payload, so this is what un-renders the double
                // chest into two singles for every client in range.
                const auto& pp = chestPair->position();
                resendChestActorChunks(srv_, lvl, (int32_t)pp.x, (int32_t)pp.z,
                                       (int32_t)pp.x, (int32_t)pp.z, false);
            }
        }
    } else if (blockId == block::FURNACE || blockId == block::BURNING_FURNACE ||
               blockId == block::SIGN_POST || blockId == block::WALL_SIGN) {
        // Vanilla FurnaceBlock::breakBlock — input, fuel and output spill
        // in every game mode, like every other container.
        if (blockId == block::FURNACE || blockId == block::BURNING_FURNACE) {
            if (auto furnaceTile =
                    std::dynamic_pointer_cast<tile::TileFurnace>(lvl->getTile(x, y, z))) {
                auto contents = furnaceTile->inventory()->getContents();
                for (const auto& entry : contents) {
                    const auto& stack = entry.second;
                    if (stack.isEmpty())
                        continue;
                    double mx, my, mz;
                    scatterDropMotion(mx, my, mz);
                    dropItem(x + 0.5, y + 0.5, z + 0.5, stack.id, (uint8_t)stack.count,
                             stack.meta, mx, my, mz, 10, stack.nbt);
                }
            }
        }
        lvl->removeTile(x, y, z);
        lvl->dropResidentTileBlob(x, y, z); // same phantom-tile rule as chests
    }

    // Update neighboring redstone components.
    cursestone::redstone::notifyNeighbors(lvl, srv_, x, y, z);

    // Wake liquid neighbors so the removed cell floods vanilla-style.
    cursestone::block::LiquidFlow::onBlockChanged(lvl, x, y, z);

    // Update falling blocks above the removed block.
    lvl->checkFallingSupport(x, y + 1, z);

    // Prepare the block update packet.
    auto ubp = std::make_shared<network::protocol::UpdateBlockPacket>();
    ubp->x = x;
    ubp->z = z;
    ubp->y = (uint8_t)y;
    ubp->blockId = 0;
    ubp->blockData = 0;
    ubp->flags = network::protocol::UpdateBlockPacket::FLAG_ALL_PRIORITY;

    // Send the break effect and sound at the block center. The 1.1.x
    // client reads the destroy payload as id in the low byte and meta in
    // bits 8..11 (reference DestroyBlockParticle).
    auto partEv = std::make_shared<network::protocol::LevelEventPacket>();
    partEv->evid = network::protocol::LevelEventPacket::EVENT_PARTICLE_DESTROY;
    partEv->x = (float)x + 0.5f;
    partEv->y = (float)y + 0.5f;
    partEv->z = (float)z + 0.5f;
    partEv->data = ((int32_t)blockId & 0xFF) | ((int32_t)(blockData & 0x0F) << 8);

    // Send updates to players whose view distance includes this chunk.
    int32_t pk_cx = x >> 4;
    int32_t pk_cz = z >> 4;
    int broadcastTo = 0, broadcastOk = 0;
    if (srv_) {
        for (auto& other : srv_->playersSnapshotRef()) {
            if (!other)
                continue;
            if (other->getWorld() != lvl)
                continue; // Chunk coordinates repeat across worlds: a
                          // viewer of another world must never receive a
                          // block update for this world's cells.
            if (!other->canSeeBlock(pk_cx, pk_cz))
                continue;
            ++broadcastTo;
            if (!other->spawned())
                continue;
            other->sendPacket(ubp);
            other->sendPacket(partEv);
            ++broadcastOk;
        }
    }

    // Remove fire that loses its supporting block.
    if (y + 1 < 256 && lvl->getBlockId(x, y + 1, z) == block::FIRE) {
        lvl->setBlock(x, y + 1, z, 0, 0);
        auto fubp = std::make_shared<network::protocol::UpdateBlockPacket>();
        fubp->x = x;
        fubp->z = z;
        fubp->y = (uint8_t)(y + 1);
        fubp->blockId = 0;
        fubp->blockData = 0;
        fubp->flags = network::protocol::UpdateBlockPacket::FLAG_ALL_PRIORITY;
        if (srv_) {
            for (auto& other : srv_->playersSnapshotRef()) {
                if (!other || other->getWorld() != lvl)
                    continue;
                if (!other->canSeeBlock(cx, cz))
                    continue;
                if (!other->spawned())
                    continue;
                other->sendPacket(fubp);
            }
        }
    }

    // Remove the matching half of doors and beds.
    if (hasPair) {
        uint8_t pairId = lvl->getBlockId(pairX, pairY, pairZ);
        bool pairMatches = false;
        switch (blockId) {
        case block::WOODEN_DOOR:
        case block::IRON_DOOR:
            // Match the same door's opposite half.
            pairMatches = (pairId == blockId) &&
                          ((lvl->getBlockData(pairX, pairY, pairZ) & 0x08) != (blockData & 0x08));
            break;
        case block::BED_BLOCK:
            pairMatches = (pairId == block::BED_BLOCK) &&
                          // Match the opposite bed half.
                          ((lvl->getBlockData(pairX, pairY, pairZ) & 0x08) != (blockData & 0x08));
            break;
        default:
            break;
        }
        if (pairMatches) {
            mcp_chunk_t* pch = lvl->chunks().getChunkIfLoaded(pairX >> 4, pairZ >> 4);
            if (pch) {
                mcp_chunk_set_block_full(pch, pairX & 15, pairY, pairZ & 15, 0, 0);
                mcp_chunk_recalculate_height_map(pch);
                pch->dirty = true;

                auto pubp = std::make_shared<network::protocol::UpdateBlockPacket>();
                pubp->x = pairX;
                pubp->z = pairZ;
                pubp->y = (uint8_t)pairY;
                pubp->blockId = 0;
                pubp->blockData = 0;
                pubp->flags = network::protocol::UpdateBlockPacket::FLAG_ALL_PRIORITY;
                int32_t pcx = pairX >> 4, pcz = pairZ >> 4;
                for (auto& other : srv_->playersSnapshotRef()) {
                    if (!other)
                        continue;
                    if (other->getWorld() != lvl)
                        continue;
                    if (!other->canSeeBlock(pcx, pcz))
                        continue;
                    if (!other->spawned())
                        continue;
                    other->sendPacket(pubp);
                }
                // Update redstone and falling blocks near the removed half.
                cursestone::redstone::notifyNeighbors(lvl, srv_, pairX, pairY, pairZ);
                lvl->checkFallingSupport(pairX, pairY + 1, pairZ);
            }
        }
    }

    // Drop items unless the player is in creative mode.
    if (!creative) {
        // Apply block-breaking exhaustion.
        addExhaustion(0.025f, event::player::PlayerExhaustEvent::CAUSE_MINING);
        if (blockId == block::SNOW_LAYER) {
            // Vanilla TopSnowBlock::getResourceCount — a mined layer
            // spills one snowball per two layers, at least one.
            int layers = (blockData & 0x07) + 1;
            int count = layers / 2 > 1 ? layers / 2 : 1;
            dropItem(x + 0.5, y + 0.5, z + 0.5, item::SNOWBALL, (uint8_t)count, 0);
        } else {
            // Use the item ID for doors and beds.
            auto drop = (forcedDropId != 0) ? std::make_pair(forcedDropId, forcedDropMeta)
                                            : block::blockDropFor(blockId, blockData);
            // Vanilla harvest rule: tool-gated blocks only yield their
            // drop when the held tool reaches the required tier.
            if (drop.first != 0 && block::canHarvest((uint8_t)blockId, held)) {
                dropItem(x + 0.5, y + 0.5, z + 0.5, drop.first, 1, drop.second);
            }
        }
    }

    if (srv_ && srv_->debugMode()) {
        utils::MainLogger::get().info("[BLOCK] " + cfg_.username + " broke block at " +
                                      std::to_string(x) + "," + std::to_string(y) + "," +
                                      std::to_string(z) + " (was id=" + std::to_string(blockId) +
                                      " data=" + std::to_string(blockData) + ")");
        // Log block-update delivery diagnostics.
        utils::MainLogger::get().info(
            "[BLOCK-SYNC] break at chunk " + std::to_string(pk_cx) + "," + std::to_string(pk_cz) +
            " flags=" + hex8(network::protocol::UpdateBlockPacket::FLAG_ALL_PRIORITY) +
            " -> in_view=" + std::to_string(broadcastTo) + " sent=" + std::to_string(broadcastOk));
    }
}

namespace {

// Checks whether an ID belongs to a stair block.
bool isStairsId(uint8_t id) {
    switch (id) {
    case 53:
    case 67:
    case 108:
    case 109:
    case 114:
    case 128:
    case 134:
    case 135:
    case 136:
    case 156:
    case 163:
    case 164:
    case 180:
    case 203:
        return true;
    default:
        return false;
    }
}

// Computes block metadata for placement.
uint8_t computeVanillaPlacementMeta(uint8_t blockId, uint8_t baseData, uint8_t face, float yaw,
                                    float hitY) {
    using block::BlockOrientation;
    const uint8_t q = BlockOrientation::quadrant(yaw); // South, west, north, east.

    // Stairs face the player.
    if (isStairsId(blockId)) {
        return BlockOrientation::stairsMeta(q);
    }

    // Slab metadata stores the variant and upper-half flag.
    if (blockId == 44 /*SLAB*/ || blockId == block::SLAB_WOOD || blockId == block::DOUBLE_SLAB_ID ||
        blockId == block::DOUBLE_SLAB_WOOD) {
        return (uint8_t)((baseData & 0x07) | ((face != 0 && hitY > 0.5f) ? 0x08 : 0x00));
    }

    switch (blockId) {
    // Blocks facing the player.
    case block::FURNACE:
    case block::BURNING_FURNACE:
    case block::CHEST:
    case block::DISPENSER:
    case block::DROPPER:
        return BlockOrientation::horizontalFaceMeta(q);

    // Blocks attached to the clicked face.
    case block::LADDER:
    case block::WALL_SIGN:
    case block::STONE_BUTTON:
        return BlockOrientation::ladderMeta(face);
    case block::TORCH:
        return BlockOrientation::torchMeta(face);
    case block::LEVER:
        return BlockOrientation::leverMeta(face, face != 0 && hitY > 0.5f);
    case block::VINE:
        return BlockOrientation::vineMeta(face);

    // Trapdoors use yaw and the upper-half flag.
    case block::TRAPDOOR:
    case block::TRAPDOOR_IRON:
        return (uint8_t)(BlockOrientation::trapdoorMeta(q) |
                         ((face != 0 && hitY > 0.5f) ? 0x04 : 0x00));

    // Rotate the anvil according to yaw.
    case block::ANVIL:
        return BlockOrientation::anvilMeta(q);

    // These blocks face away from the player.
    case block::PUMPKIN:
    case block::LIT_PUMPKIN:
    case block::UNPOWERED_REPEATER:
    case block::POWERED_REPEATER:
        return (uint8_t)((baseData & 0x0C) | BlockOrientation::yawToMetaOpposite(yaw));

    // Set the axis from the clicked face.
    case block::LOG:
    case 157: /* LOG2 */
    case block::QUARTZ_BLOCK:
    case block::HAY_BALE:
        return BlockOrientation::axisMeta(face, baseData);

    // Preserve metadata for blocks without special placement rules.
    default:
        return baseData;
    }
}

// Vanilla double-chest pairing at placement (BlockChest.onBlockAdded →
// checkForSurroundingChests): the chest just placed joins the first
// adjacent single chest it can legally pair with. A legal pair needs the
// two blocks side by side PERPENDICULAR to their facing — two chests
// stacked front-to-back stay separate singles, exactly like vanilla.
// When both facings are legal but differ, the older chest rotates so the
// pair faces the direction the just-placed chest was given (the
// observable vanilla behavior: the last placement decides the pair's
// facing). Returns the paired half, or null when the chest stays single.
std::shared_ptr<tile::TileChest> tryPairPlacedChest(
    cursestone::Server* srv, world::World* lvl, int32_t x, int32_t y, int32_t z,
    const std::shared_ptr<tile::TileChest>& placed, uint8_t placedMeta) {
    // Side index = block metadata direction: 2=north, 3=south, 4=west, 5=east.
    static const int32_t sdx[6] = {0, 0, 0, 0, -1, 1};
    static const int32_t sdz[6] = {0, 0, -1, 1, 0, 0};

    for (int side = 2; side <= 5; ++side) {
        int32_t nx = x + sdx[side];
        int32_t nz = z + sdz[side];
        if (lvl->getBlockId(nx, y, nz) != block::CHEST)
            continue;
        auto other = std::dynamic_pointer_cast<tile::TileChest>(lvl->getTile(nx, y, nz));
        if (!other || other == placed)
            continue;
        if (placed->isPaired() || other->isPaired())
            continue; // never expand an existing double chest

        const bool sideIsX = (side >= 4); // neighbor sits east/west of the placed chest
        const bool faceIsZ = (placedMeta == 2 || placedMeta == 3);
        const bool perpendicular = (faceIsZ == sideIsX);
        if (!perpendicular)
            continue;
        const uint8_t otherMeta = lvl->getBlockData(nx, y, nz);
        const bool otherPerpendicular =
            sideIsX ? (otherMeta == 2 || otherMeta == 3) : (otherMeta == 4 || otherMeta == 5);
        if (!otherPerpendicular)
            continue; // neighbor faces along the pair axis (front-to-back) — stays single
        if (otherMeta != placedMeta) {
            // The pair must share one facing: rotate the older half to the
            // direction the newly placed chest was given.
            lvl->setBlock(nx, y, nz, block::CHEST, placedMeta);
            broadcastBlockChange(srv, lvl, nx, y, nz, block::CHEST, placedMeta);
        }
        placed->setPair(other);
        return other;
    }
    return nullptr;
}

} // namespace

// Hatches a spawn egg on the tapped face. On protocol 84 the egg's aux
// value IS the entity network id, so the CreativeItems catalog aux values
// (10 chicken, 32 zombie, 48 wither skeleton, ...) feed the mob registry
// directly: each egg spawns exactly the mob it renders. The spawn cell is
// the tapped face's neighbor (the same target block placement uses);
// because standing mobs have no physics, the cell drops to the first
// solid ground below it (bounded walk) instead of leaving the mob frozen
// in mid-air over a ledge. The cell itself must be free — an egg tapped
// against a wall face without space refuses like a blocked placement.
void Player::handleSpawnEggUse(world::World* lvl, int placeX, int placeY, int placeZ,
                               uint16_t eggAux, uint8_t face) {
    if (!lvl)
        return;
    if (placeY < 0 || placeY >= 255)
        return;

    const int32_t type = (int32_t)(eggAux & 0xFF);
    if (!entity::isValidMobType(type)) {
        // Unknown egg aux values (bootstrapped catalogs, edited clients)
        // refuse instead of sending a network id the client may not render.
        resyncUseTarget(this, lvl, placeX, placeY, placeZ, face);
        if (srv_ && srv_->debugMode()) {
            utils::MainLogger::get().info("[EGG] " + cfg_.username + " used spawn egg aux=" +
                                          std::to_string(type) + " — no such entity");
        }
        return;
    }

    // The hatch cell must be air or replaceable; solid walls refuse. The
    // chunk must already be resident — a tap at the far edge of the view
    // radius refuses instead of generating chunks synchronously mid-tick
    // (the same rule the door placement below follows).
    int32_t hatchCx = ((int32_t)placeX) >> 4, hatchCz = ((int32_t)placeZ) >> 4;
    if (!lvl->chunks().getChunkIfLoaded(hatchCx, hatchCz)) {
        resyncUseTarget(this, lvl, placeX, placeY, placeZ, face);
        return;
    }
    const uint8_t cellId = lvl->getBlockId(placeX, placeY, placeZ);
    if (cellId != 0 && !cursestone::block::LiquidFlow::isReplaceableId(cellId)) {
        resyncUseTarget(this, lvl, placeX, placeY, placeZ, face);
        return;
    }

    // Drop to the first solid ground below the hatch cell so the mob
    // stands on terrain instead of floating in it (no physics to settle
    // it later). Bounded to 16 cells — below that the egg hatches at the
    // tapped cell and the mob simply stands there.
    int spawnY = placeY;
    for (int drop = 0; drop < 16 && spawnY > 0; ++drop) {
        const uint8_t below = lvl->getBlockId(placeX, spawnY - 1, placeZ);
        if (below != 0 && block::Block::get(below)->isSolid())
            break;
        --spawnY;
    }

    if (lvl->spawnMob(type, (double)placeX + 0.5, (double)spawnY, (double)placeZ + 0.5,
                      yaw(), 0.0f) < 0) {
        // Registry cap reached or the chunk refused to load: keep the
        // egg so the use is never consumed without a mob.
        resyncUseTarget(this, lvl, placeX, placeY, placeZ, face);
        return;
    }

    // Consume one egg in survival (the doors/rows above share the rule:
    // `(cfg_.gamemode & 1) != 0` marks creative).
    if (!(cfg_.gamemode & 1) && inv_) {
        int held = inv_->heldSlot();
        auto cur = inv_->getItem(held);
        if (!cur.isEmpty()) {
            if (cur.count > 1) {
                cur.count -= 1;
                inv_->setItem(held, cur);
            } else {
                inv_->clear(held);
            }
            sendInventory();
        }
    }
}

void Player::handleBlockPlace(int x, int y, int z, uint8_t face, int16_t heldItemId,
                              uint8_t heldCount, uint16_t heldDamage, float fx, float fy,
                              float fz) {
    if (!spawned_.load(std::memory_order_relaxed))
        return;
    if (!getWorld())
        return;

    // Face 0xFF represents using an item in the air.
    if (face == 0xFF) {
        handleUseItemAir(heldItemId);
        return;
    }

    // A block-targeted use never starts the bow or eat pose: the client
    // sends this packet for a plain tap on a block too, and a tap must not
    // show the tension animation to other players. The pose only starts
    // from the air-use path (face 0xFF); any block use clears it.
    if (face <= 5 && bow_pose_active_ && srv_) {
        bow_start_action_ = -1;
        broadcastBowPose(false);
    }

    // Calculate the target placement position.
    int placeX = x, placeY = y, placeZ = z;
    switch (face) {
    case 0:
        placeY--;
        break; // Bottom.
    case 1:
        placeY++;
        break; // Top.
    case 2:
        placeZ--;
        break; // North.
    case 3:
        placeZ++;
        break; // South.
    case 4:
        placeX--;
        break; // West.
    case 5:
        placeX++;
        break; // East.
    default:
        return;
    }
    auto* lvl = getWorld();

    // Vanilla placement target: when the tapped block itself is
    // replaceable (snow layer, tall grass, dead bush...), the placement
    // goes INTO the tapped cell instead of the face neighbor. The touch
    // client predicts exactly this, so placing next to the target left
    // every tap on a snow layer desynced — the client showed the new
    // block inside the layer while the server stacked it on top, and the
    // layer looked wiped by a plain tap. Liquids stay out: buckets and
    // scoops resolve their own target cell below.
    // One lookup serves the whole activation/dispatch section: the tapped
    // cell id drives the replaceable adjust, the air resync and every
    // interactive block below. Nothing in between can change it —
    // redstone::tryInteract leaves the world untouched when the tapped
    // block is none of its business, and every interaction it does handle
    // returns immediately.
    const uint8_t targetId = lvl->getBlockId(x, y, z);

    // Vanilla placement target: when the tapped block itself is
    // replaceable (snow layer, tall grass, dead bush...), the placement
    // goes INTO the tapped cell instead of the face neighbor. The touch
    // client predicts exactly this, so placing next to the target left
    // every tap on a snow layer desynced — the client showed the new
    // block inside the layer while the server stacked it on top, and the
    // layer looked wiped by a plain tap. Liquids stay out: buckets and
    // scoops resolve their own target cell below.
    if (!cursestone::block::LiquidFlow::isLiquidId(targetId) &&
        cursestone::block::LiquidFlow::isReplaceableId(targetId)) {
        placeX = x;
        placeY = y;
        placeZ = z;
    }

    // Handle redstone interactions before placement.
    if (!sneaking_ && cursestone::redstone::tryInteract(lvl, srv_, x, y, z, this)) {
        return;
    }

    if (targetId == 0) {
        resyncUseTarget(this, lvl, x, y, z, face);
        return;
    }

    const bool sneakLocked = sneaking_;

    if (!sneakLocked) {
        item::ItemStack heldStack;
        heldStack.id = (uint16_t)heldItemId;
        heldStack.meta = (uint8_t)(heldDamage & 0xFF);
        heldStack.count = heldCount;
        auto ev = event::EventManager::get().fire<event::player::PlayerInteractEvent>(
            this, event::player::PlayerInteractEvent::RIGHT_CLICK_BLOCK, x, y, z, (int)face,
            heldStack);
        if (ev.isCancelled()) {
            // Restore client state after a cancelled interaction.
            resyncUseTarget(this, lvl, x, y, z, face);
            return;
        }
    }

    // Open chests instead of placing blocks against them.
    if (!sneakLocked && targetId == block::CHEST) {
        openChestAt(x, y, z);
        return;
    }

    // Open furnaces instead of placing blocks against them.
    if (!sneakLocked && (targetId == block::FURNACE ||
                         targetId == block::BURNING_FURNACE)) {
        openFurnaceAt(x, y, z);
        return;
    }

    // Use beds for sleeping when not sneaking.
    if (!sneakLocked && targetId == block::BED_BLOCK) {
        // Beds explode when used in the Nether.
        if (lvl->dimension() == 1) {
            world::Explosion boom(world::Position((double)x, (double)y, (double)z,
                                                  Server::getInstance().getWorldShared(
                                                      lvl->name())),
                                  6.0f, true, false);
            boom.explode();
            return;
        }

        // Find the head half of the bed.
        uint8_t meta = lvl->getBlockData(x, y, z);
        int headX = x, headY = y, headZ = z;
        if ((meta & 0x08) == 0) {
            static const int dx4[4] = {0, 0, -1, 1}; // North, south, west, east.
            static const int dz4[4] = {-1, 1, 0, 0};
            bool found = false;
            for (int i = 0; i < 4; ++i) {
                int nx = x + dx4[i], nz = z + dz4[i];
                if (lvl->getBlockId(nx, y, nz) == block::BED_BLOCK &&
                    (lvl->getBlockData(nx, y, nz) & 0x08) == 0x08) {
                    headX = nx;
                    headY = y;
                    headZ = nz;
                    found = true;
                    break;
                }
            }
            if (!found) {
                sendTranslation("tile.bed.notValid");
                return;
            }
        }

        // Touching a bed binds the respawn point to it even during the
        // day (sleeping below re-binds it too); the rule can be turned
        // off with gameplay.bed-spawn in cursestone.yml.
        if (!srv_ || srv_->bedSpawnEnabled()) {
            setSpawn(headX, headY, headZ, /*save*/ true);
            sendMessage(TC::GRAY + "Respawn point set");
        }

        // Sleeping itself is a night-only affordance.
        int32_t t = lvl->time() % world::World::TIME_FULL;
        bool isNight = (t >= world::World::TIME_NIGHT && t < world::World::TIME_SUNRISE);
        if (!isNight) {
            sendTranslation("tile.bed.noSleep");
            return;
        }

        // Attempt to sleep and report occupied beds.
        if (!sleepOn(headX, headY, headZ)) {
            sendTranslation("tile.bed.occupied");
        }
        return;
    }

    if (!sneakLocked && targetId == block::WORKBENCH && srv_ && srv_->debugMode()) {
        utils::MainLogger::get().info("[CRAFT] " + cfg_.username + " opened crafting table at " +
                                      std::to_string(x) + "," + std::to_string(y) + "," +
                                      std::to_string(z));
    }

    // Item use only starts where block activation ended — vanilla runs
    // onBlockActivated before any item use. The old pre-activation returns
    // for food and splash potions sat ABOVE this line and silently ate
    // every tap on a furnace, chest, bed or lever while something was
    // held, so containers only ever opened on an empty hand. Food still
    // never places a block and potions still throw, but only when no
    // interactive block consumed the tap.

    // Splash potions throw when nothing interactive took the tap.
    if (heldItemId == (int16_t)item::ITEM_SPLASH_POTION) {
        throwSplashPotion();
        return;
    }

    // Spawn eggs (item 383) hatch their mob on the tapped face. Vanilla
    // lets them work while sneaking — the sneak lock only suppresses
    // interactive block use, which already returned above.
    if (heldItemId == (int16_t)item::SPAWN_EGG) {
        handleSpawnEggUse(lvl, placeX, placeY, placeZ, heldDamage, face);
        return;
    }

    // Food/drink never continues into block placement: eating is driven
    // by the air-use path (face 0xFF), so a block tap either activated
    // something above or is a no-op for food.
    bool heldIsFood = false;
    if (inv_) {
        item::ItemStack heldNow = inv_->getHeldItem();
        item::Item* heldDef = item::Item::get(heldNow.id);
        heldIsFood = heldDef && heldDef->isFood(heldNow.meta);
    }
    if (heldIsFood)
        return;

    // Placement never targets a cell outside the world height.
    if (placeY < 0 || placeY >= 256)
        return;

    // Determine the block to place from the held item.
    uint8_t placedBlockId = 0; // Zero means no placement.
    uint8_t placedBlockData = 0;
    bool consumeItem = false;    // Whether to consume one item.
    bool skipPlaceSound = false; // Whether to skip the placement sound.
    bool swapBucket = false;     // Whether the held bucket turns empty (pour).
    (void)heldCount;             // Kept for API compatibility.
    (void)fx;
    (void)fz; // Only fy affects placement orientation.

    if (heldItemId == 0) {
        constexpr uint8_t FIRE_ID = 51;
        uint8_t targetId = lvl->getBlockId(x, y, z);
        if (!sneakLocked && targetId == FIRE_ID) {
            // Get the chunk containing the fire.
            int32_t tcx = x >> 4, tcz = z >> 4;
            if (mcp_chunk_t* tch = lvl->chunks().getChunkIfLoaded(tcx, tcz)) {
                int tlx = x & 15, tlz = z & 15;
                mcp_chunk_set_block_full(tch, tlx, y, tlz, 0, 0);
                tch->dirty = true;
                cursestone::redstone::notifyNeighbors(lvl, srv_, x, y, z);
                // Update falling blocks above the removed fire.
                lvl->checkFallingSupport(x, y + 1, z);

                // Broadcast the block update.
                auto ubp = std::make_shared<network::protocol::UpdateBlockPacket>();
                ubp->x = x;
                ubp->z = z;
                ubp->y = (uint8_t)y;
                ubp->blockId = 0;
                ubp->blockData = 0;
                ubp->flags = network::protocol::UpdateBlockPacket::FLAG_ALL_PRIORITY;
                if (srv_) {
                    for (auto& other : srv_->playersSnapshotRef()) {
                        if (!other)
                            continue;
                        if (other->getWorld() != getWorld())
                            continue; // Same world.
                        if (!other->canSeeBlock(tcx, tcz))
                            continue;
                        other->sendPacket(ubp);
                    }
                }
            }
            return;
        }
        // Resync the target when using an empty hand.
        resyncUseTarget(this, lvl, x, y, z, face);
        if (srv_ && srv_->debugMode()) {
            utils::MainLogger::get().info("[BLOCK] " + cfg_.username +
                                          " attempted place with empty hand — ignored");
        }
        return;
    } else if (heldItemId == 193 || heldItemId == 194 || heldItemId == 195 || heldItemId == 196 ||
               heldItemId == 197 || heldItemId == 324 || heldItemId == 330) {

        uint8_t doorId = (heldItemId == 330) ? item::IRON_DOOR_BLOCK : item::DOOR_BLOCK;

        if (placeY + 1 >= 256)
            return; // The upper half would exceed the world height.

        int32_t cxLower = placeX >> 4, czLower = placeZ >> 4;
        mcp_chunk_t* chLower = lvl->chunks().getChunkIfLoaded(cxLower, czLower);
        if (!chLower)
            return; // Do not generate chunks synchronously.
        int localXLower = placeX & 15, localZLower = placeZ & 15;
        uint8_t existingLower = mcp_chunk_get_block_id(chLower, localXLower, placeY, localZLower);
        if (existingLower != 0 &&
            !cursestone::block::LiquidFlow::isReplaceableId(existingLower))
            return; // The lower cell is occupied.

        // Chunks span the full vertical world height.
        uint8_t existingUpper =
            mcp_chunk_get_block_id(chLower, localXLower, placeY + 1, localZLower);
        if (existingUpper != 0 &&
            !cursestone::block::LiquidFlow::isReplaceableId(existingUpper))
            return; // The upper cell is occupied.

        // Neither door half may appear inside an entity hitbox.
        if (placementOverlapsEntity(lvl, srv_,
                                    placementCollisionBox(placeX, placeY, placeZ, doorId)) ||
            placementOverlapsEntity(lvl, srv_,
                                    placementCollisionBox(placeX, placeY + 1, placeZ, doorId)))
            return;

        uint8_t doorFacing =
            block::BlockOrientation::doorMeta(block::BlockOrientation::quadrant(yaw()));

        uint8_t lowerData =
            doorFacing &
            0x03; // Lower-half orientation.
        uint8_t upperData =
            0x08 |
            (doorFacing &
             0x03); // Upper-half flag and orientation.

        mcp_chunk_set_block_full(chLower, localXLower, placeY, localZLower, doorId, lowerData);
        mcp_chunk_set_block_full(chLower, localXLower, placeY + 1, localZLower, doorId, upperData);
        chLower->dirty = true;

        broadcastBlockChange(srv_, lvl, placeX, placeY, placeZ, doorId, lowerData);
        broadcastBlockChange(srv_, lvl, placeX, placeY + 1, placeZ, doorId, upperData);

        // Play the placement sound for doors — the 1.1.x sound event
        // channel's SOUND_PLACE resolves the block sound from the id in
        // extraData.
        lvl->broadcastLevelSoundEvent(
            (float)placeX, (float)placeY, (float)placeZ,
            network::protocol::LevelSoundEventPacket::SOUND_PLACE, 1,
            (int32_t)doorId);

        cursestone::redstone::notifyNeighbors(lvl, srv_, placeX, placeY, placeZ);
        cursestone::redstone::notifyNeighbors(lvl, srv_, placeX, placeY + 1, placeZ);

        if (!(cfg_.gamemode & 1) && inv_) { // Survival mode only.
            int held = inv_->heldSlot();
            auto cur = inv_->getItem(held);
            if (!cur.isEmpty()) {
                if (cur.count > 1) {
                    cur.count -= 1;
                    inv_->setItem(held, cur);
                } else {
                    inv_->clear(held);
                }
            }
        }
        return;
    } else if (heldItemId == item::BED) {

        int32_t cxB = placeX >> 4, czB = placeZ >> 4;
        mcp_chunk_t* chB = lvl->chunks().getChunkIfLoaded(cxB, czB);
        if (!chB)
            return;
        int localXB = placeX & 15, localZB = placeZ & 15;

        // Require solid ground beneath the bed.
        {
            if (placeY == 0)
                return;
            uint8_t belowId = lvl->getBlockId(placeX, placeY - 1, placeZ);
            if (block::Block::get(belowId)->isTransparent())
                return;
        }

        uint8_t bedMeta = block::BlockOrientation::quadrant(yaw());
        static const int8_t headDX[4] = {0, -1, 0, 1}; // South, west, north, east.
        static const int8_t headDZ[4] = {1, 0, -1, 0};
        int headX = placeX + headDX[bedMeta & 0x03];
        int headZ = placeZ + headDZ[bedMeta & 0x03];

        // Ensure the head cell is empty and supported.
        if (headX < -1000000 || headZ < -1000000)
            return; // Guard against invalid coordinates.
        int32_t headCx = headX >> 4, headCz = headZ >> 4;
        mcp_chunk_t* chHead =
            (headCx == cxB && headCz == czB) ? chB : lvl->chunks().getChunkIfLoaded(headCx, headCz);
        if (!chHead)
            return;
        if (lvl->getBlockId(headX, placeY, headZ) != 0 &&
            !cursestone::block::LiquidFlow::isReplaceableId(
                lvl->getBlockId(headX, placeY, headZ)))
            return;
        {
            if (placeY == 0)
                return;
            uint8_t belowHeadId = lvl->getBlockId(headX, placeY - 1, headZ);
            if (block::Block::get(belowHeadId)->isTransparent())
                return;
        }

        // The foot and head cells may not appear inside an entity hitbox.
        if (placementOverlapsEntity(
                lvl, srv_, placementCollisionBox(placeX, placeY, placeZ, block::BED_BLOCK)) ||
            placementOverlapsEntity(
                lvl, srv_, placementCollisionBox(headX, placeY, headZ, block::BED_BLOCK)))
            return;

        // Allow plugins to cancel bed placement.
        {
            auto ev = event::EventManager::get().fire<event::block::BlockPlaceEvent>(
                this, math::Vector3{(double)placeX, (double)placeY, (double)placeZ},
                (int)block::BED_BLOCK);
            if (ev.isCancelled()) {
                // Both predicted halves go back to the server's truth.
                resyncUseTarget(this, lvl, x, y, z, face);
                sendSelfBlockUpdate(this, headX, placeY, headZ,
                                    lvl->getBlockId(headX, placeY, headZ),
                                    lvl->getBlockData(headX, placeY, headZ));
                return;
            }
        }

        mcp_chunk_set_block_full(chB, localXB, placeY, localZB, block::BED_BLOCK,
                                 bedMeta & 0x07); // Foot.
        mcp_chunk_set_block_full(chHead, headX & 15, placeY, headZ & 15, block::BED_BLOCK,
                                 (uint8_t)((bedMeta & 0x07) | 0x08)); // Head.
        chB->dirty = true;
        chHead->dirty = true;

        broadcastBlockChange(srv_, lvl, placeX, placeY, placeZ, block::BED_BLOCK, bedMeta & 0x07);
        broadcastBlockChange(srv_, lvl, headX, placeY, headZ, block::BED_BLOCK,
                             (uint8_t)((bedMeta & 0x07) | 0x08));

        // Play the bed placement sound on the 1.1.x sound event channel.
        lvl->broadcastLevelSoundEvent(
            (float)placeX, (float)placeY, (float)placeZ,
            network::protocol::LevelSoundEventPacket::SOUND_PLACE, 1,
            (int32_t)block::BED_BLOCK);

        cursestone::redstone::notifyNeighbors(lvl, srv_, placeX, placeY, placeZ);
        cursestone::redstone::notifyNeighbors(lvl, srv_, headX, placeY, headZ);

        if (!(cfg_.gamemode & 1) && inv_) { // Survival mode only.
            int held = inv_->heldSlot();
            auto cur = inv_->getItem(held);
            if (!cur.isEmpty()) {
                if (cur.count > 1) {
                    cur.count -= 1;
                    inv_->setItem(held, cur);
                } else {
                    inv_->clear(held);
                }
            }
        }
        return;
    } else if (heldItemId == 33 || heldItemId == item::STICKY_PISTON) {
        uint8_t pistonId =
            (heldItemId == item::STICKY_PISTON) ? block::STICKY_PISTON : block::PISTON_ID;

        int32_t cxP = placeX >> 4, czP = placeZ >> 4;
        mcp_chunk_t* chP = lvl->chunks().getChunkIfLoaded(cxP, czP);
        if (!chP)
            return;
        int localXP = placeX & 15, localZP = placeZ & 15;
        uint8_t existingP = mcp_chunk_get_block_id(chP, localXP, placeY, localZP);
        if (existingP != 0 && !cursestone::block::LiquidFlow::isReplaceableId(existingP))
            return;

        // A piston may not appear inside an entity hitbox.
        if (placementOverlapsEntity(lvl, srv_,
                                    placementCollisionBox(placeX, placeY, placeZ, pistonId)))
            return;

        float pitchDeg = pitch();
        uint8_t pistonFacing;
        if (pitchDeg <= -60.0f) {
            pistonFacing = 1; // Point upward.
        } else if (pitchDeg >= 60.0f) {
            pistonFacing = 0; // Point downward.
        } else {
            // Use the player's horizontal facing direction.
            pistonFacing =
                block::BlockOrientation::pistonMeta(block::BlockOrientation::quadrant(yaw()));
        }

        mcp_chunk_set_block_full(chP, localXP, placeY, localZP, pistonId, pistonFacing);
        chP->dirty = true;
        broadcastBlockChange(srv_, lvl, placeX, placeY, placeZ, pistonId, pistonFacing);
        cursestone::redstone::notifyNeighbors(lvl, srv_, placeX, placeY, placeZ);

        if (!(cfg_.gamemode & 1) && inv_) {
            int held = inv_->heldSlot();
            auto cur = inv_->getItem(held);
            if (!cur.isEmpty()) {
                if (cur.count > 1) {
                    cur.count -= 1;
                    inv_->setItem(held, cur);
                } else {
                    inv_->clear(held);
                }
            }
        }
        return;
    } else if (heldItemId == item::SIGN) {
        // Place a standing sign on top or a wall sign on a side.
        if (face == 0)
            return;
        if (face == 1) {
            placedBlockId = block::SIGN_POST; // Standing sign.
            placedBlockData =
                (uint8_t)(((int)std::floor((yaw() + 180.0f) * 16.0f / 360.0f + 0.5f)) & 0x0F);
        } else {
            placedBlockId = block::WALL_SIGN; // Wall sign.
            placedBlockData = block::BlockOrientation::ladderMeta(face);
        }
        consumeItem = !(cfg_.gamemode & 1); // Survival mode only.
    } else if (heldItemId >= 1 && heldItemId <= 255) {
        // Place the block item with the appropriate orientation.
        placedBlockId = static_cast<uint8_t>(heldItemId);
        placedBlockData = computeVanillaPlacementMeta(
            (uint8_t)heldItemId, (uint8_t)(heldDamage & 0x0F), face, yaw(), fy);
        consumeItem = !(cfg_.gamemode & 1); // Survival mode only.
    } else if (heldItemId == 331) {
        // Place redstone dust.
        placedBlockId = 55;
        placedBlockData = 0;
        consumeItem = !(cfg_.gamemode & 1);
    } else if (heldItemId == item::ITEM_BUCKET) {
        // Vanilla ItemBucket on the 0.15 wire: one item id, the aux value
        // picks the variant — 0 empty, 8 water, 10 lava, 1 milk.
        uint8_t bucketAux = heldDamage & 0xFF;
        if (bucketAux == 8 || bucketAux == 10) {
            // Bucket pour goes through the event bus BEFORE the shared
            // placement path below: cancelling leaves the world, the
            // inventory and the held bucket untouched and resyncs the
            // client's predicted target (no partial pour).
            item::ItemStack bucketStack;
            bucketStack.id = (uint16_t)heldItemId;
            bucketStack.meta = bucketAux;
            bucketStack.count = heldCount;
            auto bucket_ev = event::EventManager::get().fire<event::player::PlayerBucketEvent>(
                this, bucketStack, (bucketAux == 8) ? 8 : 10, placeX, placeY, placeZ,
                event::player::PlayerBucketEvent::BucketAction::POUR);
            if (bucket_ev.isCancelled()) {
                resyncUseTarget(this, lvl, x, y, z, face);
                return;
            }
            // Pour: place the liquid block; the shared path's onBlockChanged
            // runs the vanilla onPlace pass (lava solidifies against water)
            // and schedules the first flow tick.
            placedBlockId = (bucketAux == 8) ? 8 : 10;
            placedBlockData = 0;
            skipPlaceSound = true;
            swapBucket = !(cfg_.gamemode & 1);
        } else if (bucketAux == 0) {
            // Scoop a source liquid cell (draining it).
            int32_t scoopX = x, scoopY = y, scoopZ = z;
            uint8_t scoopId = lvl->getBlockId(scoopX, scoopY, scoopZ);
            if (!cursestone::block::LiquidFlow::isLiquidId(scoopId)) {
                scoopX = placeX;
                scoopY = placeY;
                scoopZ = placeZ;
                scoopId = lvl->getBlockId(scoopX, scoopY, scoopZ);
            }
            if (cursestone::block::LiquidFlow::isLiquidId(scoopId) &&
                lvl->getBlockData(scoopX, scoopY, scoopZ) == 0) {
                bool scoopWater = cursestone::block::LiquidFlow::isWaterId(scoopId);
                // Fill goes through its own event before anything moves:
                // cancelling keeps the liquid cell and the empty bucket
                // exactly as they were (no partial fill, no lost buckets).
                item::ItemStack emptyBucket;
                emptyBucket.id = (uint16_t)heldItemId;
                emptyBucket.meta = 0;
                emptyBucket.count = heldCount;
                auto fill_ev =
                    event::EventManager::get().fire<event::player::PlayerBucketFillEvent>(
                        this, emptyBucket, scoopWater ? 8 : 10, scoopX, scoopY, scoopZ);
                if (fill_ev.isCancelled()) {
                    resyncUseTarget(this, lvl, x, y, z, face);
                    return;
                }
                lvl->setBlock(scoopX, scoopY, scoopZ, 0, 0);
                broadcastBlockChange(srv_, lvl, scoopX, scoopY, scoopZ, 0, 0);
                if (inv_) {
                    int held = inv_->heldSlot();
                    auto cur = inv_->getItem(held);
                    if (cur.count <= 1) {
                        item::ItemStack filled;
                        filled.id = item::ITEM_BUCKET;
                        filled.meta = scoopWater ? 8 : 10;
                        filled.count = 1;
                        inv_->setItem(held, filled);
                    } else {
                        cur.count -= 1;
                        cur.meta = scoopWater ? 8 : 10;
                        inv_->setItem(held, cur);
                    }
                }
            } else {
                resyncUseTarget(this, lvl, x, y, z, face);
            }
            return;
        } else {
            // Milk drinks through the air-use path only.
            resyncUseTarget(this, lvl, x, y, z, face);
            return;
        }
    } else if (sneakLocked && heldItemId > 255) {
        // Prevent item use while sneaking.
        if (srv_ && srv_->debugMode()) {
            utils::MainLogger::get().info("[SNEAK] " + cfg_.username +
                                          " tried to use item id=" + std::to_string(heldItemId) +
                                          " while crouching — blocked (vanilla)");
        }
        resyncUseTarget(this, lvl, x, y, z, face);
        return;
    } else if (heldItemId == 259 && !sneakLocked) {
        // Handle flint and steel activation.
        item::ItemFlintSteel::onActivate(lvl, this, placeX, placeY,
                                         placeZ,  // Target air cell.
                                         x, y, z, // Clicked block.
                                         face);
        return; // Activation already updates the world.
    } else {
        // Reject items that cannot place blocks.
        resyncUseTarget(this, lvl, x, y, z, face);
        if (srv_ && srv_->debugMode()) {
            utils::MainLogger::get().info("[BLOCK] " + cfg_.username + " used non-block item id=" +
                                          std::to_string(heldItemId) + " — no placement");
        }
        return;
    }

    // Place the block at the target position.
    int32_t cx = placeX >> 4;
    int32_t cz = placeZ >> 4;

    mcp_chunk_t* ch = lvl->chunks().getChunkIfLoaded(cx, cz);
    if (!ch) {
        if (srv_ && srv_->debugMode()) {
            utils::MainLogger::get().info(
                "[BLOCK] " + cfg_.username + " tried to place block in unloaded chunk (" +
                std::to_string(cx) + "," + std::to_string(cz) + ") — ignored");
        }
        return;
    }

    int localX = placeX & 15;
    int localZ = placeZ & 15;

    uint8_t existing = mcp_chunk_get_block_id(ch, localX, placeY, localZ);
    constexpr uint8_t FIRE_ID = 51;
    if (existing != 0 && existing != FIRE_ID &&
        !cursestone::block::LiquidFlow::isReplaceableId(existing)) {
        // Vanilla mayPlace: the cell must be air or a replaceable block
        // (water, lava, tall grass, fire...) to accept the placement.
        resyncUseTarget(this, lvl, x, y, z, face);
        return;
    }

    // Vanilla mayPlace also refuses cells whose collision volume would
    // intersect an entity hitbox — the player's own body included, feet
    // and head cells alike. Blocks without a collision volume (liquids,
    // plants, torches...) stay placeable, so a bucket still pours onto
    // the pourer.
    if (placementOverlapsEntity(lvl, srv_,
                                placementCollisionBox(placeX, placeY, placeZ, placedBlockId))) {
        resyncUseTarget(this, lvl, x, y, z, face);
        return;
    }

    // Allow plugins to cancel block placement.
    {
        auto ev = event::EventManager::get().fire<event::block::BlockPlaceEvent>(
            this, math::Vector3{(double)placeX, (double)placeY, (double)placeZ},
            (int)placedBlockId);
        if (ev.isCancelled()) {
            // Same contract as every vanilla refusal above: the clicked
            // cell, the target cell and the held stack go back to the
            // client's truth (it already predicted both changes).
            resyncUseTarget(this, lvl, x, y, z, face);
            return;
        }
    }

    // Update the chunk with the placed block.
    mcp_chunk_set_block_full(ch, localX, placeY, localZ, placedBlockId, placedBlockData);
    ch->dirty = true;

    // Vanilla UPDATE_ALL onPlace + neighbor pass for the placed block
    // (liquid placement starts flowing; neighbors of water wake up).
    cursestone::block::LiquidFlow::onBlockChanged(lvl, placeX, placeY, placeZ);

    // Register signs so their text persists after reloading.
    if (placedBlockId == block::SIGN_POST || placedBlockId == block::WALL_SIGN) {
        auto sign = std::make_shared<tile::TileSign>(
            cursestone::world::Position((double)placeX, (double)placeY, (double)placeZ));
        sign->setCreator(cfg_.uuid);
        lvl->setTile(placeX, placeY, placeZ, sign);
    }

    // Register the chest block entity immediately (like vanilla, the
    // block actor exists as soon as the block does) and try to pair it
    // with an adjacent single chest — two chests placed together become
    // one vanilla double chest. The tile compounds go out after the
    // placement broadcast below (see the chest spawn there): the pair
    // tags (pairx/pairz) must ride behind the cell's block update for
    // the client to render both halves as one large chest.
    std::shared_ptr<tile::TileChest> placedChest, chestPair;
    if (placedBlockId == block::CHEST) {
        placedChest = std::make_shared<tile::TileChest>(
            cursestone::world::Position((double)placeX, (double)placeY, (double)placeZ));
        lvl->setTile(placeX, placeY, placeZ, placedChest);
        chestPair = tryPairPlacedChest(srv_, lvl, placeX, placeY, placeZ, placedChest,
                                       placedBlockData);
    }

    // Update neighboring redstone components.
    cursestone::redstone::notifyNeighbors(lvl, srv_, placeX, placeY, placeZ);

    // Consume one item in survival mode; a poured bucket swaps to an
    // empty one instead of being destroyed (vanilla ItemBucket swap).
    if (inv_ && !(cfg_.gamemode & 1) && (consumeItem || swapBucket)) {
        int held = inv_->heldSlot();
        auto cur = inv_->getItem(held);
        if (!cur.isEmpty()) {
            if (swapBucket) {
                if (cur.count > 1) {
                    cur.count -= 1;
                    cur.meta = 0;
                    inv_->setItem(held, cur);
                } else {
                    item::ItemStack empty;
                    empty.id = item::ITEM_BUCKET;
                    empty.meta = 0;
                    empty.count = 1;
                    inv_->setItem(held, empty);
                }
            } else if (cur.count > 1) {
                cur.count -= 1;
                inv_->setItem(held, cur);
            } else {
                inv_->clear(held);
            }
        }
    }

    // Prepare the block update packet.
    auto ubp = std::make_shared<network::protocol::UpdateBlockPacket>();
    ubp->x = placeX;
    ubp->z = placeZ;
    ubp->y = (uint8_t)placeY;
    ubp->blockId = placedBlockId;
    ubp->blockData = placedBlockData;
    ubp->flags = network::protocol::UpdateBlockPacket::FLAG_ALL_PRIORITY;

    // Prepare the block placement sound. It rides the 1.1.x sound event
    // packet (SOUND_PLACE) whose extraData selects the placed block's
    // sound.
    auto sndEv = std::make_shared<network::protocol::LevelSoundEventPacket>();
    sndEv->sound = network::protocol::LevelSoundEventPacket::SOUND_PLACE;
    sndEv->x = (float)placeX;
    sndEv->y = (float)placeY;
    sndEv->z = (float)placeZ;
    sndEv->extraData = (int32_t)placedBlockId;

    // Send updates to players who can see the chunk.
    int32_t pk_cx = placeX >> 4;
    int32_t pk_cz = placeZ >> 4;
    int placeInView = 0, placeSent = 0;
    if (srv_) {
        for (auto& other : srv_->playersSnapshotRef()) {
            if (!other)
                continue;
            if (other->getWorld() != getWorld())
                continue; // Same world.
            if (!other->canSeeBlock(pk_cx, pk_cz))
                continue;
            ++placeInView;
            if (!other->spawned())
                continue;
            other->sendPacket(ubp);
            // Fire, water, and lava do not play placement sounds.
            if (!skipPlaceSound)
                other->sendPacket(sndEv);
            ++placeSent;
        }
    }

    // Send sign data after registering and broadcasting the block.
    if (placedBlockId == block::SIGN_POST || placedBlockId == block::WALL_SIGN) {
        auto t = lvl->getTile(placeX, placeY, placeZ);
        if (t)
            sendBlockEntityData(placeX, placeY, placeZ, *t, nullptr);
    }

    // Chest actor binding, after the placement broadcast. A single chest
    // keeps the light path: the block update auto-creates the client's
    // actor and the compound refreshes it with the name tags. A PAIRED
    // chest re-streams the halves' chunk(s) instead (resendChestActorChunks):
    // the pair tags only rebind from the chunk payload, so that is what
    // makes the two halves render as one large chest the moment they are
    // placed together.
    if (placedChest && srv_) {
        if (chestPair) {
            const auto& pp = placedChest->position();
            const auto& qp = chestPair->position();
            resendChestActorChunks(srv_, lvl, (int32_t)pp.x, (int32_t)pp.z,
                                   (int32_t)qp.x, (int32_t)qp.z, true);
        } else {
            auto announceChest = [&](tile::TileChest& t) {
                const auto& p = t.position();
                const int32_t tx = (int32_t)p.x, ty = (int32_t)p.y, tz = (int32_t)p.z;
                const int32_t cx = tx >> 4, cz = tz >> 4;
                if (ty < 0 || ty > 255)
                    return;
                for (auto& viewer : srv_->playersSnapshotRef()) {
                    if (!viewer || viewer->isPendingRemoval() || !viewer->spawned() ||
                        viewer->getWorld() != lvl)
                        continue;
                    if (!viewer->canSeeBlock(cx, cz) || !viewer->isChunkLoaded(cx, cz))
                        continue;
                    viewer->sendTileBlockUpdate(tx, ty, tz);
                    viewer->sendBlockEntityData(tx, ty, tz, t, viewer.get());
                }
            };
            announceChest(*placedChest);
        }
    }

    lvl->checkFallingSupport(placeX, placeY, placeZ);

    if (srv_ && srv_->debugMode()) {
        utils::MainLogger::get().info(
            "[BLOCK] " + cfg_.username + " placed block at " + std::to_string(placeX) + "," +
            std::to_string(placeY) + "," + std::to_string(placeZ) +
            " (id=" + std::to_string(placedBlockId) + " data=" + std::to_string(placedBlockData) +
            " fromItem=" + std::to_string(heldItemId) + ")");
        // Log block-placement delivery diagnostics.
        utils::MainLogger::get().info(
            "[BLOCK-SYNC] place at chunk " + std::to_string(pk_cx) + "," + std::to_string(pk_cz) +
            " -> in_view=" + std::to_string(placeInView) + " sent=" + std::to_string(placeSent));
    }
}

bool Player::canInteract(math::Vector3 pos, double maxDistance) const {
    double dx = pos.x - pos_.x;
    double dy = pos.y - pos_.y;
    double dz = pos.z - pos_.z;
    return (dx * dx + dy * dy + dz * dz) <= maxDistance * maxDistance;
}

// Reference Player::canInteract: the reach measures from the attacker's
// eye line (1.62 above the feet) and the target must lie roughly ahead of
// the facing direction (the direction-plane dot difference tolerates up
// to maxDiff behind the eye line).
bool Player::canInteract(math::Vector3 pos, double maxDistance, double maxDiff) const {
    constexpr double kEyeHeight = 1.62;
    const double dx = pos.x - pos_.x;
    const double dy = pos.y - (pos_.y + kEyeHeight);
    const double dz = pos.z - pos_.z;
    if (dx * dx + dy * dy + dz * dz > maxDistance * maxDistance)
        return false;
    // The reference direction plane is the normalized horizontal facing.
    math::Vector3 dir = getDirectionVector();
    const double len = std::sqrt(dir.x * dir.x + dir.z * dir.z);
    if (len <= 1e-9)
        return true; // Degenerate straight-down facing: only the range applies.
    const double fx = dir.x / len;
    const double fz = dir.z / len;
    const double dot = fx * pos_.x + fz * pos_.z;
    const double dotTarget = fx * pos.x + fz * pos.z;
    return (dotTarget - dot) >= -maxDiff;
}
std::vector<item::ItemStack> Player::getDrops() const {
    std::vector<item::ItemStack> drops;
    if (inv_) {
        for (int i = 0; i < inventory::PlayerInventory::SIZE; ++i) {
            auto it = inv_->getItem(i);
            if (!it.isEmpty())
                drops.push_back(it);
        }
    }
    return drops;
}
} // namespace cursestone