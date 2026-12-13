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
// World implementation; connects the provider and chunk manager for disk persistence.
#include "World.h"

#include "entity/ai/MobAIManager.h"
#include <chrono>
#include "world/format/Chunk.h"
#include "world/format/WorldProvider.h"
#include "world/format/WorldProviderManager.h"
#include "world/format/ChunkAdapter.h"
#include "world/generator/Generator.h"
#include "world/generator/Flat.h"
#include "world/generator/Nether.h"
#include "world/generator/EmptyGenerator.h"
#include "plugin/core/PluginRegistries.h"
#include "plugin/api/BindRuntime.h"
#include "world/generator/vgen/VgenSource.h"
#include "world/MobChunkCodec.h"
#include "utils/CRaii.h"
#include "utils/MainLogger.hpp"
#include "tile/Tile.h"
#include "tile/TileChest.h"
#include "tile/TileFurnace.h"
#include "tile/TileSign.h"
#include "tile/TileFactory.h"
#include "nbt/NBT.h"
#include "nbt/tag/CompoundTag.h"
#include "nbt/tag/ByteTag.h"
#include "nbt/tag/FloatTag.h"
#include "nbt/tag/ListTag.h"
#include "nbt/tag/StringTag.h"
#include "player/PlayerInternal.h" // kEyeHeight — the player-body wire Y convention
#include "Player.h"
#include "Server.h"
#include "block/BlockIds.h"
#include "block/Block.h"
#include "block/BlockFire.h"
#include "block/LiquidFlow.h"
#include "item/ItemConstants.h"
#include "network/protocol/LevelEventPacket.h"
#include "network/protocol/LevelSoundEventPacket.h"
#include "network/protocol/PlaySoundPacket.h"
#include "world/sound/Sound.h"
#include "world/sound/SoundCatalog.h"
#include "world/sound/TNTPrimeSound.h"
#include "network/protocol/UpdateBlockPacket.h"
#include "network/protocol/AddEntityPacket.h"
#include "item/ItemPotion.h"
#include "network/protocol/ExplodePacket.h"
#include <cmath>
#include "network/protocol/RemoveEntityPacket.h"
#include "network/protocol/MoveEntityPacket.h"
#include "network/protocol/SetEntityMotionPacket.h"
#include "network/protocol/SetEntityDataPacket.h"
#include "network/protocol/MobEffectPacket.h"
#include "network/protocol/AddItemEntityPacket.h"
#include "network/protocol/AddPlayerPacket.h"
#include "network/protocol/PlayerListPacket.h"
#include "network/protocol/MovePlayerPacket.h"
#include "network/protocol/MobArmorEquipmentPacket.h"
#include "network/protocol/MobEquipmentPacket.h"
#include "item/ItemStack.h"
#include <array>
#include "world/particle/Particle.h"
#include "world/particle/FloatingTextParticle.h"
#include "world/particle/ParticleNames.h"
#include "world/particle/ParticleFamily.h"
#include "world/particle/GenericParticle.h"
#include "entity/EntityTypes.h"
#include "entity/Human.h"
#include "entity/EntityItemDrop.h"
#include "plugin/core/PluginRegistries.h"
#include "event/EventManager.h"
#include "event/entity/EntityDamageEvent.h"
#include "event/entity/EntityDamageByEntityEvent.h"
#include "event/entity/EntityDeathEvent.h"
#include "event/entity/EntityEffectEvent.h"
#include "event/entity/EntityEffectRemoveEvent.h"
#include "event/entity/ProjectileHitEvent.h"
#include "event/world/WeatherChangeEvent.h"
#include "event/entity/EntitySpawnEvent.h"
#include "event/entity/EntityDespawnEvent.h"
#include "event/entity/EntityTeleportEvent.h"
#include "event/world/ChunkLoadEvent.h"
#include "event/world/ChunkUnloadEvent.h"
#include "network/protocol/EntityEventPacket.h"
#include "world/Explosion.h"
#include "item/ItemIds.h"
#include "network/protocol/SetTimePacket.h"
#include "network/protocol/UpdateBlockPacket.h"
#include "scheduler/ServerScheduler.h"
#include "scheduler/Task.h"
#include <cmath>

#include <sys/stat.h>
#include <sys/types.h>
#include "utils/PlatformCompat.h"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <algorithm>
#include <fstream>
#include <cstddef>
#include <map>
#include <sstream>
#include <string>

namespace cursestone::world {

// Creates the directory and any missing parent directories.
static void ensureDir(const std::string& path) {
    if (path.empty())
        return;
    std::string partial;
    partial.reserve(path.size());
    size_t i = 0;
    // Skip to leading '/' so we don't try to mkdir("") first.
    if (path[0] == '/') {
        partial += '/';
        i = 1;
    }
    while (i <= path.size()) {
        if (i == path.size() || path[i] == '/') {
            if (!partial.empty() && partial != "/") {
                struct stat st{};
                if (::stat(partial.c_str(), &st) != 0) {
                    ::mkdir(partial.c_str(), 0755);
                }
            }
        }
        if (i < path.size() && path[i] == '/')
            partial += '/';
        else if (i < path.size())
            partial += path[i];
        ++i;
    }
}

World::World(WorldConfig cfg) : cfg_(std::move(cfg)), light_(*this) {
    chunks_.setOwningWorld(this);
    if (cfg_.dimension == 0 && cfg_.generator == "nether") {
        cfg_.dimension = 1;
    }

    std::string worldsRoot = cfg_.dataPath.empty() ? "worlds" : (cfg_.dataPath + "/worlds");
    std::string worldDir = worldsRoot + "/" + cfg_.name;
    ensureDir(worldsRoot);
    ensureDir(worldDir);

    portals_path_ = worldDir + "/portals.dat";
    portals_.load(portals_path_);

    // Mob persistence is chunk persistence: the records come back per
    // chunk when the chunk enters the level (reconcileMobsForChunk, wired
    // through on_chunk_installed_ below). A world saved by a pre-region
    // build still carries its mobs.dat beside level.dat — the one-time
    // migration folds those rows into the chunk entity lists before any
    // chunk can load, so the region files are the only mob storage from
    // that moment on.
    legacy_mobs_path_ = worldDir + "/mobs.dat";

    auto& mgr = format::WorldProviderManager::getInstance();
    auto provider_unique = mgr.create(cfg_.format);
    if (!provider_unique) {
        utils::MainLogger::get().warn("Unknown level format '" + cfg_.format +
                                      "'; falling back to default '" + mgr.defaultFormatName() +
                                      "'");
        provider_unique = mgr.create(mgr.defaultFormatName());
    }
    std::shared_ptr<format::WorldProvider> provider = std::move(provider_unique);
    if (provider) {
        provider->init(worldDir);
        // Settle the end seed of this world BEFORE the generator exists.
        if (provider->getSeed() != 0) {
            // Existing world: level.dat is the authority.
            cfg_.seed = provider->getSeed();
            // The day cycle is world state too: resume the stored time so a
            // world that was saved at night does not come back at dawn on
            // the next boot. The value is kept in the [0, 24000) tick band
            // the rest of the server works in.
            int64_t stored = provider->getCurrentTime() % 24000;
            if (stored < 0)
                stored += 24000;
            cfg_.time = (int32_t)stored;
        } else {
            provider->setSeed(cfg_.seed);
        }
    }

    // Plugin-registered generators go first (F5 consult): a name the
    // registry knows builds through its factory, everything else falls
    // through to the built-in switch below.
    if (auto pluginGen = registry::PluginRegistries::get().createGenerator(cfg_.generator))
        generator_ = std::move(pluginGen);
    else if (cfg_.generator == "flat") {
        // Default flat preset: bedrock / 2x dirt / grass.
        std::vector<generator::FlatLayer> layers = {
            {7, 1}, // Bedrock.
            {3, 2}, // Dirt.
            {2, 1}, // Grass.
        };
        generator_ = std::make_shared<generator::Flat>(std::move(layers));
    } else if (cfg_.generator == "nether") {
        generator_ = std::make_shared<generator::Nether>(cfg_.seed);
    } else if (cfg_.generator == "void" || cfg_.generator == "empty") {
        generator_ = std::make_shared<generator::EmptyGenerator>();
    } else {
        // "normal" is the default generator: the vanilla overworld
        // generator ported from the restored MCPE 1.0.0 sources
        // (downported to 0.15).
        generator_ = std::make_shared<generator::VgenSource>(cfg_.seed);
    }

    // Get the spawn position from the generator.
    mcp_vector3_t gen_spawn = generator_->getSpawn();
    spawn_ = mcp_v3(gen_spawn.x, gen_spawn.y, gen_spawn.z);

    if (provider) {
        // Apply the generator's spawn to the provider.
        provider->setSpawn(math::Vector3{gen_spawn.x, gen_spawn.y, gen_spawn.z});
        provider->setCurrentTime(cfg_.time);
        if (provider->getSpawn().y > 0) {
            spawn_ = mcp_v3(provider->getSpawn().x + 0.5, provider->getSpawn().y,
                            provider->getSpawn().z + 0.5);
        }
        utils::MainLogger::get().debug("World '" + cfg_.name + "' loaded from " + worldDir +
                                      " (format=" + provider->getName() +
                                      ", seed=" + std::to_string(cfg_.seed) +
                                      ", generator=" + cfg_.generator + ")");
    } else {
        utils::MainLogger::get().error("Failed to create level provider for format '" +
                                       cfg_.format + "' — chunks will be in-memory only!");
    }

    chunks_.setProvider(provider);
    chunks_.setGenerator(generator_);
    // Give the vanilla generator a live-chunk sink: feature writes that
    // cross a chunk border reach chunks that are already generated/loaded
    // directly, and only wait in the spill queue for chunks still pending.
    // Without this, a tree whose canopy lands in an earlier-populated
    // neighbor loses those blocks (half trees).
    if (auto* vgen = dynamic_cast<generator::VgenSource*>(generator_.get())) {
        vgen->setNeighborSink(&chunks_);
        chunks_.setSpillQueue(vgen);
    }
    // The nether generator runs the same virtual-neighborhood plumbing
    // (glowstone clusters, fortress pieces and springs all spill across
    // borders), so wire the sink for it too.
    if (auto* nether = dynamic_cast<generator::Nether*>(generator_.get())) {
        nether->setNeighborSink(&chunks_);
        chunks_.setSpillQueue(nether);
    }
    // Structure tile blobs (chest NBT from generation) that land in a live
    // chunk or install with it materialize as registry tiles through this
    // hook — the block/tile pair is never split long enough for a save
    // pass to rebuild tile_entities without the chest.
    chunks_.setTileBlobSink([this](const uint8_t* data, size_t len) {
        applyTileBlob(data, len);
    });
    // The vanilla rule at the generation seam: a spill that replaces a
    // block-entity block kills that block's tile with it. Without this, a
    // lake refill or a later structure pass that writes over a generated
    // chest leaves the registry tile standing over foreign terrain — a
    // block actor the 0.15 client cannot bind, i.e. an invisible chest.
    chunks_.setOnSpillTileBlockOverwrite([this](int32_t x, int32_t y, int32_t z) {
        removeTile(x, y, z);
    });
    provider_ = provider;
    chunks_.setOnChunkAdded([this](int32_t cx, int32_t cz, bool full) {
        onChunkAdded(cx, cz, full);
    });
    chunks_.setOnChunkInstalled([this](int32_t cx, int32_t cz) {
        queueLiquidWake(cx, cz);
        // Mob restore rides the same boundary: the chunk's entity list
        // becomes live records the moment the chunk goes live, before any
        // viewer stream or save pass can observe it.
        reconcileMobsForChunk(cx, cz);
    });

    // Migration must precede every chunk load (the spawn snap below
    // already forces the spawn chunk resident): a chunk reconciled before
    // its migrated rows were folded in would come up empty and a later
    // save of that chunk would wipe the very mobs being migrated.
    migrateLegacyMobs();

    {
        int32_t sbx = (int32_t)std::floor(spawn_.x);
        int32_t sbz = (int32_t)std::floor(spawn_.z);
        if (chunks_.getChunk(sbx >> 4, sbz >> 4) != nullptr) {
            for (int y = 127; y > 0; --y) {
                uint8_t id = getBlockId(sbx, y, sbz);
                if (id == 0)
                    continue; // Air.
                if (id == block::LEAVES || id == block::LEAVES_2)
                    continue; // Canopy.
                if (id == block::BEDROCK)
                    continue;
                uint8_t above = getBlockId(sbx, y + 1, sbz);
                if (above == 0 || above == block::WATER || above == block::FLOWING_WATER) {
                    spawn_.y = (double)y + 1.0;
                    break;
                }
                // Solid with solid above (tree trunk / overhang): keep down.
            }
            if (provider_) {
                provider_->setSpawn(math::Vector3{(double)spawn_.x, spawn_.y, (double)spawn_.z});
            }
            utils::MainLogger::get().debug(
                "Spawn snapped to terrain: " + std::to_string((int)spawn_.x) + ", " +
                std::to_string((int)spawn_.y) + ", " + std::to_string((int)spawn_.z));
        }
    }

    // The AI driver runs on this world's tick thread and mutates mobs
    // only through the same functions plugins use, so it is created
    // with the world and torn down with it.
    mob_ai_ = std::make_unique<entity::ai::MobAIManager>(this);
}

World::~World() {
    // F11: every Lua handle to this world expires with it.
    plugin::invalidateHandles<world::World>(this);
    if (provider_)
        provider_->shutdown();
}

namespace {
bool dropBlockSolid(uint8_t id);
bool fallableBlockId(uint8_t id);
} // namespace

uint8_t World::getBlockId(int32_t x, int32_t y, int32_t z) {
    int32_t cx = x >> 4, cz = z >> 4;
    mcp_chunk_t* c = chunks_.getChunkIfLoaded(cx, cz);
    if (!c)
        return 0;
    return mcp_chunk_get_block_id(c, x & 15, y, z & 15);
}

std::vector<physics::BlockBox> World::collisionBoxes(mcp_aabb_t region) {
    std::vector<physics::BlockBox> out;
    collisionBoxes(region, out);
    return out;
}

void World::collisionBoxes(mcp_aabb_t region, std::vector<physics::BlockBox>& out) {
    out.clear();
    out.reserve(16);

    int x0 = (int)std::floor(region.minX), x1 = (int)std::ceil(region.maxX);
    int y0 = (int)std::floor(region.minY), y1 = (int)std::ceil(region.maxY);
    int z0 = (int)std::floor(region.minZ), z1 = (int)std::ceil(region.maxZ);

    for (int bx = x0; bx <= x1; ++bx) {
        for (int by = y0; by <= y1; ++by) {
            for (int bz = z0; bz <= z1; ++bz) {
                uint8_t id = getBlockId(bx, by, bz);
                if (!dropBlockSolid(id))
                    continue;

                mcp_aabb_t local = mcp_aabb_make(0.0, 0.0, 0.0, 1.0, 1.0, 1.0);
                block::Block* b = block::Block::get(id);
                if (b) {
                    mcp_aabb_t bb = b->getBoundingBox();
                    if (bb.maxX > bb.minX && bb.maxY > bb.minY && bb.maxZ > bb.minZ) {
                        local = bb;
                    }
                }

                physics::BlockBox box;
                box.x = bx;
                box.y = by;
                box.z = bz;
                box.box = mcp_aabb_make(local.minX + bx, local.minY + by, local.minZ + bz,
                                        local.maxX + bx, local.maxY + by, local.maxZ + bz);
                out.push_back(box);
            }
        }
    }
}

uint8_t World::getBlockData(int32_t x, int32_t y, int32_t z) {
    int32_t cx = x >> 4, cz = z >> 4;
    mcp_chunk_t* c = chunks_.getChunkIfLoaded(cx, cz);
    if (!c)
        return 0;
    return mcp_chunk_get_block_data(c, x & 15, y, z & 15);
}

bool World::setFurnaceFlame(int32_t x, int32_t y, int32_t z, bool lit) {
    int32_t cx = x >> 4, cz = z >> 4;
    mcp_chunk_t* c = chunks_.getChunkIfLoaded(cx, cz);
    if (!c)
        return false;
    const uint8_t want = lit ? (uint8_t)block::BURNING_FURNACE : (uint8_t)block::FURNACE;
    const uint8_t have = mcp_chunk_get_block_id(c, x & 15, y, z & 15);
    if (have == want)
        return false;
    const uint8_t data = mcp_chunk_get_block_data(c, x & 15, y, z & 15);
    mcp_chunk_set_block_full(c, x & 15, y, z & 15, want, data);
    c->dirty = true;
    return true;
}

void World::setBlock(int32_t x, int32_t y, int32_t z, uint8_t id, uint8_t data,
                     bool notifyLiquid) {
    int32_t cx = x >> 4, cz = z >> 4;
    if (mcp_chunk_t* c = chunks_.getChunkIfLoaded(cx, cz)) {
        const uint8_t oldId = getBlockId(x, y, z);
        mcp_chunk_set_block_full(c, x & 15, y, z & 15, id, data);
        mcp_chunk_recalculate_height_map_column(c, x & 15, z & 15);
        c->dirty = true;
        // The reference updateBlockLight gate: the relight sweep carries
        // information only when the write changes the cell's light
        // emission. A write between two non-emitting blocks re-derives the
        // same block light the box already holds, and running the sweep on
        // every liquid cell of a spread wave is what blew the tick budget.
        if (block::Block::lightEmission(oldId) != 0 ||
            block::Block::lightEmission(id) != 0)
            light_.relightAround(x, y, z, LightEngine::kRelightRadius);

        if (y >= 0 && y < 256) {
            if (id == block::AIR) {
                checkFallingSupport(x, y + 1, z);
            } else if (fallableBlockId(id)) {
                checkFallingSupport(x, y, z);
            }
        }

        // Vanilla UPDATE_NEIGHBORS: wake/solidify the liquid neighbors.
        if (notifyLiquid && y >= 0 && y < 256)
            block::LiquidFlow::onBlockChanged(this, x, y, z);
    }
}

// File-scope install-storm detector for the adaptive light drain (see
// World::tick). Chunk installs arrive from the generation/disk worker
// threads via the on_chunk_added_ hook, so the counter is a plain
// relaxed atomic; only the tick thread reads and resets it. Kept here
// instead of a World member so the header set (and the plugin ABI
// stamp it feeds) stays untouched.
std::atomic<uint32_t> g_recentChunkInstalls{0};

// Entries the light drain may process per tick while an install storm
// is running. The drain's wall-clock cap still bounds every tick; this
// only widens how much work fits under the cap before the queue
// empties.
constexpr int32_t kLightStormBudget = 8;
constexpr uint32_t kLightStormInstalls = 4;

void World::onChunkAdded(int32_t cx, int32_t cz, bool full) {
    g_recentChunkInstalls.fetch_add(1, std::memory_order_relaxed);
    light_.onChunkAdded(cx, cz, full);
    // Residency notice (F4): every install — disk load or generation —
    // reports itself once the chunk is live in this world.
    event::world::ChunkLoadEvent ev(this, cx, cz, full);
    event::EventManager::get().call(ev);
}

// How many freshly installed chunks get their dynamic-liquid scan per
// tick, and how many liquid cells those scans may hand to the scheduler
// per tick. Every wake cell is one scheduled block tick, and the
// scheduler runs a hard-capped 64 tasks per tick: feeding it a few dozen
// cells per tick keeps the queue short during rapid exploration flights,
// exactly like the reference block ticking queue that drains gradually
// once a chunk goes live. Chunks with more wake cells than the budget
// resume from their scan cursor on the next tick.
constexpr int32_t kLiquidWakeBudget = 6;
constexpr int32_t kWakeSchedulePerTick = 32;

void World::queueLiquidWake(int32_t cx, int32_t cz) {
    // Called from the generation worker thread: queue only, exactly like
    // LightEngine::onChunkAdded. Skip duplicates — one cross-border
    // structure can install the same chunk twice in one tick.
    const uint64_t key = packChunkPos(cx, cz);
    std::lock_guard<std::mutex> lk(liquid_wake_mtx_);
    if (!liquid_wake_keys_.insert(key).second)
        return;
    liquid_wake_.push_back({cx, cz, 0});
}

void World::processLiquidWakes(int32_t budget) {
    if (liquid_wake_.empty())
        return;

    std::vector<LiquidWake> resume;
    {
        std::lock_guard<std::mutex> lk(liquid_wake_mtx_);
        int32_t schedules = kWakeSchedulePerTick;
        int32_t scanned = 0;
        while (!liquid_wake_.empty() && scanned < budget && schedules > 0) {
            LiquidWake w = liquid_wake_.front();
            liquid_wake_.pop_front();
            mcp_chunk_t* c = chunks_.getChunkIfLoaded(w.cx, w.cz);
            if (!c) {
                // Unloaded again before its turn; harmless.
                liquid_wake_keys_.erase(packChunkPos(w.cx, w.cz));
                continue;
            }
            // The only generated liquid that still receives a tick is a
            // cell the generator or an old save left DYNAMIC (flowing id):
            // interrupted player flows, village pools, spring cells. One
            // vanilla tick lets them finish or settle, and the result is
            // saved — the cost is a handful of cells once per chunk, not a
            // storm. STILL liquid (oceans, rivers, lakes, lava falls) never
            // wakes: generated terrain is generated settled, exactly like
            // the reference, where a static liquid block only re-enters the
            // simulation when a NEIGHBOUR BLOCK CHANGES (World::setBlock →
            // LiquidFlow::onBlockChanged). Waking still water on install
            // would turn every river bend and waterfall the player walks
            // past into a live cascade — hundreds of UpdateBlockPackets per
            // second, one client re-tessellation each: the "FPS tank near
            // water". The scan walks each section's block array linearly
            // from the cursor; unallocated sections are pure air and skip
            // in one step.
            const int32_t bx = w.cx << 4, bz = w.cz << 4;
            uint32_t cell = w.next_cell;
            while (cell < 16 * 16 * 128 && schedules > 0) {
                const uint8_t secY = (uint8_t)(cell >> 12);
                const mcp_chunk_section_t* s = mcp_chunk_get_section(c, secY);
                if (!s || !s->blocks) {
                    cell = (cell & ~0xFFFu) + 0x1000u; // empty section
                    continue;
                }
                const uint32_t si = cell & 0xFFFu;
                const uint8_t id = s->blocks[si];
                if (block::LiquidFlow::isDynamicLiquidId(id)) {
                    block::LiquidFlow::scheduleTick(
                        this, bx + (int32_t)(si & 15),
                        (int32_t)(secY << 4) + (int32_t)(si >> 8),
                        bz + (int32_t)((si >> 4) & 15));
                    --schedules;
                }
                ++cell;
            }
            if (cell >= 16 * 16 * 128) {
                liquid_wake_keys_.erase(packChunkPos(w.cx, w.cz));

                // Neighbour border strips: dynamic liquid on the edge of an
                // already live chunk resumes its run when this chunk goes
                // live (a flow interrupted by the chunk frontier). Small
                // fixed sweep, best effort within the same schedule budget.
                static constexpr struct {
                    int32_t dx, dz;
                    int lx, lz;
                } kRims[4] = {{1, 0, 0, -1}, {-1, 0, 15, -1}, {0, 1, -1, 0}, {0, -1, -1, 15}};
                for (const auto& r : kRims) {
                    if (schedules <= 0)
                        break;
                    mcp_chunk_t* nc = chunks_.getChunkIfLoaded(w.cx + r.dx, w.cz + r.dz);
                    if (!nc)
                        continue;
                    const int32_t nbx = (w.cx + r.dx) << 4, nbz = (w.cz + r.dz) << 4;
                    for (int t = 0; t < 16 && schedules > 0; ++t) {
                        const int lx = r.lx >= 0 ? r.lx : t;
                        const int lz = r.lz >= 0 ? r.lz : t;
                        for (int y = 0; y < 128 && schedules > 0; ++y) {
                            const uint8_t id = mcp_chunk_get_block_id(nc, lx, y, lz);
                            if (block::LiquidFlow::isDynamicLiquidId(id)) {
                                block::LiquidFlow::scheduleTick(this, nbx | lx, y, nbz | lz);
                                --schedules;
                            }
                        }
                    }
                }
            } else {
                w.next_cell = cell;
                resume.push_back(w);
            }
            ++scanned;
        }
        // Partially scanned chunks keep their place in the rotation.
        for (const LiquidWake& w : resume)
            liquid_wake_.push_back(w);
    }
}

int World::save() {
    // Portal registry: tiny text file, rewritten on every full save.
    portals_.save(portals_path_);
    // Mob rosters ride the same flush: chunks whose mobs changed get
    // their entity list rebuilt right before the dirty-chunk sweep.
    syncMobsToChunks();
    syncTilesToChunks();
    int saved = chunks_.flushDirty();
    if (provider_)
        provider_->flushPendingSaves();
    if (provider_) {
        provider_->setSpawn(math::Vector3{(double)spawn_.x, (double)spawn_.y, (double)spawn_.z});
        provider_->setCurrentTime(cfg_.time);
        provider_->saveLevelData();
    }
    return saved;
}

int World::saveBudget(size_t max_chunks, uint64_t max_ms, bool write_level_data) {
    if (write_level_data)
        syncMobsToChunks();
    syncTilesToChunks();
    int saved = chunks_.flushDirtyBudget(max_chunks, max_ms);
    if (write_level_data && provider_) {
        // The level-dat pass is the autosave's full-save moment: mob
        // rosters already rode the flush above.
        provider_->setSpawn(math::Vector3{(double)spawn_.x, (double)spawn_.y, (double)spawn_.z});
        provider_->setCurrentTime(cfg_.time);
        provider_->saveLevelData();
    }
    return saved;
}

size_t World::unsavedChunkCount() const {
    return chunks_.dirtyCount();
}

// Pending block updates of one tick (main thread only). The liquid
// spread, falling blocks and snow pops write several cells per tick;
// handing every viewer its own UpdateBlockPacket per write would cross
// dozens of packets per tick. The queue dedups by cell (the reference
// Level::changedBlocks shape: the last write to a cell wins) and the
// tick flush below sends one packet per distinct changed cell when the
// world tick closes.
struct PendingBlockUpdate {
    World* world = nullptr;
    int32_t x = 0, y = 0, z = 0;
    uint8_t id = 0, data = 0;
};
std::vector<PendingBlockUpdate> g_pendingBlockUpdates;

void flushPendingBlockUpdates(World* world) {
    if (g_pendingBlockUpdates.empty())
        return;
    std::vector<PendingBlockUpdate> remaining;
    for (const PendingBlockUpdate& u : g_pendingBlockUpdates) {
        if (u.world != world) {
            remaining.push_back(u);
            continue;
        }
        auto pk = std::make_shared<network::protocol::UpdateBlockPacket>();
        pk->x = u.x;
        pk->z = u.z;
        pk->y = (uint8_t)u.y;
        pk->blockId = u.id;
        pk->blockData = u.data;
        pk->flags = network::protocol::UpdateBlockPacket::FLAG_ALL_PRIORITY;
        const int32_t cx = u.x >> 4, cz = u.z >> 4;
        for (auto& p : cursestone::Server::getInstance().playersSnapshotRef()) {
            if (!p || !p->spawned())
                continue;
            if (p->getWorld() != world)
                continue;
            if (!p->canSeeBlock(cx, cz))
                continue;
            p->sendPacket(pk);
        }
    }
    g_pendingBlockUpdates.swap(remaining);
}

void World::tick(uint64_t current_tick) {
    advanceTime(1);
    // Periodic time re-anchor (see TIME_RESYNC_INTERVAL for why the
    // client needs more than the one login-time SetTime).
    if (--time_resync_countdown_ == 0) {
        time_resync_countdown_ = TIME_RESYNC_INTERVAL;
        broadcastTimeSync();
    }
    doWeatherTick(current_tick);
    if (sleep_ticks_ > 0 && --sleep_ticks_ <= 0) {
        checkSleep();
    }
    {
        const auto light0 = std::chrono::steady_clock::now();
        // Adaptive drain width: the steady budget of 2 entries/tick keeps
        // light work bounded on an idle server, but during a view fill the
        // border queue grows faster than that, so freshly installed chunks
        // wait many ticks for their border pass while the send loop keeps
        // re-requesting them (and paying for the same work inline through
        // flushPending). When installs are streaming in and the EMA shows
        // the drain running far under its wall cap, widen the entry budget
        // for this tick; the cap still bounds the worst-case tick cost.
        const uint32_t installs =
            g_recentChunkInstalls.exchange(0, std::memory_order_relaxed);
        int32_t budget = LightEngine::kPendingBudget;
        if (installs >= kLightStormInstalls &&
            avgLightMs_ < (double)LightEngine::kTickBudgetMs * 0.5)
            budget = kLightStormBudget;
        light_.processPending(budget, LightEngine::kTickBudgetMs);
        const double lightMs = std::chrono::duration<double, std::milli>(
                                   std::chrono::steady_clock::now() - light0)
                                   .count();
        avgLightMs_ = avgLightMs_ * 0.9 + lightMs * 0.1;
    }
    processLiquidWakes(kLiquidWakeBudget);
    tickDroppedItems(current_tick);
    tickArrows(current_tick);
    tickSplashPotions(current_tick);
    tickExperienceBottles(current_tick);
    tickExperienceOrbs(current_tick);
    tickFallingBlocks(current_tick);
    tickPrimedTnts(current_tick);
    // Death windows close before the AI pass reads the records (dying
    // mobs are skipped there); an empty window costs one counter read.
    tickMobDeaths(current_tick);
    tickMobEffects(current_tick);
    // F10 plugin entities: the registry factories' live bodies tick
    // right after the death windows close and before the AI pass reads
    // the records (an object tick that walks its body through moveMob
    // must see a stable record set).
    tickPluginEntities(current_tick);
    // Mob AI last: goals and actuation read the blocks the passes above
    // may have just changed (liquid, falling blocks) and budget what is
    // left of the tick, not more.
    if (mob_ai_)
        mob_ai_->tick(current_tick);
    // Floating text viewer churn closes the tick: one cheap pass per
    // second, zero cost when the world carries no texts, then the follow
    // pass which touches only the follow-mode subset and past the
    // movement threshold.
    tickFloatingTexts(current_tick);
    tickFollowTexts(current_tick);
    // The queued block updates close the tick: one packet per distinct
    // changed cell (see sendUpdateBlock).
    flushPendingBlockUpdates(this);
}

void World::broadcastTimeSync() {
    // Single pass over the global snapshot: the recipients of THIS world are
    // collected first (stack buffer — the common case stays allocation-free)
    // and the packet is built exactly once, only when someone will get it.
    // The old shape scanned the snapshot twice and built the packet up front.
    static constexpr size_t kDirectTargets = 96;
    Player* targets[kDirectTargets];
    size_t n = 0;
    bool overflow = false;

    const auto& players = cursestone::Server::getInstance().playersSnapshotRef();
    for (auto& p : players) {
        if (!p || p->isPendingRemoval() || p->getWorld() != this)
            continue;
        if (n < kDirectTargets)
            targets[n++] = p.get();
        else
            overflow = true;
    }
    if (n == 0)
        return; // Empty world: no packet, no allocation.

    auto pk = std::make_shared<network::protocol::SetTimePacket>();
    pk->time = cfg_.time;
    for (size_t i = 0; i < n; ++i)
        targets[i]->sendPacket(pk);
    if (overflow) {
        // More players than the buffer holds: the snapshot order is stable
        // for the duration of this call, so a second pass that skips the
        // first kDirectTargets matches hands out the rest exactly once.
        size_t seen = 0;
        for (auto& p : players) {
            if (!p || p->isPendingRemoval() || p->getWorld() != this)
                continue;
            if (seen++ >= kDirectTargets)
                p->sendPacket(pk);
        }
    }
}

// ----- Block construction API (WorldEdit-style plugins) -----------------

void World::broadcastBlockUpdate(int32_t x, int32_t y, int32_t z) {
    if (y < 0 || y > 255)
        return;
    int32_t cx = x >> 4, cz = z >> 4;
    if (!chunks_.getChunkIfLoaded(cx, cz))
        return;

    // Same shape as broadcastTimeSync: collect the recipients of this
    // chunk first (stack buffer, single pass over the snapshot) and build
    // the packet only when somebody will receive it.
    static constexpr size_t kDirectTargets = 96;
    Player* targets[kDirectTargets];
    size_t n = 0;
    bool overflow = false;
    const auto& players = cursestone::Server::getInstance().playersSnapshotRef();
    for (auto& p : players) {
        if (!p || p->isPendingRemoval() || !p->spawned() || p->getWorld() != this)
            continue;
        if (!p->canSeeBlock(cx, cz))
            continue;
        if (n < kDirectTargets)
            targets[n++] = p.get();
        else
            overflow = true;
    }
    if (n == 0 && !overflow)
        return;

    auto ubp = std::make_shared<network::protocol::UpdateBlockPacket>();
    ubp->x = x;
    ubp->z = z;
    ubp->y = (uint8_t)y;
    ubp->blockId = getBlockId(x, y, z);
    ubp->blockData = getBlockData(x, y, z);
    ubp->flags = network::protocol::UpdateBlockPacket::FLAG_ALL_PRIORITY;
    for (size_t i = 0; i < n; ++i)
        targets[i]->sendPacket(ubp);
    if (overflow) {
        size_t seen = 0;
        for (auto& p : players) {
            if (!p || p->isPendingRemoval() || !p->spawned() || p->getWorld() != this)
                continue;
            if (!p->canSeeBlock(cx, cz))
                continue;
            if (seen++ >= kDirectTargets)
                p->sendPacket(ubp);
        }
    }
}

void World::spawnTileToViewers(tile::Tile& t) {
    const auto& p = t.position();
    const int32_t tx = (int32_t)p.x, ty = (int32_t)p.y, tz = (int32_t)p.z;
    const int32_t cx = tx >> 4, cz = tz >> 4;
    if (ty < 0 || ty > 255)
        return;
    if (!chunks_.getChunkIfLoaded(cx, cz))
        return; // Tile of a chunk nobody can hold yet — the chunk stream
                // carries its NBT when it first goes out.

    // Same viewer filter broadcastBlockUpdate applies: spawned, in this
    // world, chunk in view. sendBlockEntityData encodes the tile's spawn
    // compound per recipient.
    static constexpr size_t kDirectTargets = 96;
    Player* targets[kDirectTargets];
    size_t n = 0;
    bool overflow = false;
    const auto& players = cursestone::Server::getInstance().playersSnapshotRef();
    // Same viewer filter broadcastBlockUpdate applies — plus one rule the
    // tile needs beyond the block grid: the viewer must ALREADY HOLD the
    // chunk. canSeeBlock only means the chunk is inside the view radius;
    // after a teleport sweep the ring is pending re-stream, and a tile NBT
    // sent before its chunk would reach a client that rebuilds the chunk
    // on arrival and wipes the actor the tile had just bound (the
    // tile-before-chunk wire order the stream-gap check hunts for).
    // Viewers without the chunk get the tile from the chunk's own stream
    // (sendChunkTiles), so nobody is left out.
    for (auto& pl : players) {
        if (!pl || pl->isPendingRemoval() || !pl->spawned() || pl->getWorld() != this)
            continue;
        if (!pl->canSeeBlock(cx, cz) || !pl->isChunkLoaded(cx, cz))
            continue;
        if (n < kDirectTargets)
            targets[n++] = pl.get();
        else
            overflow = true;
    }
    for (size_t i = 0; i < n; ++i) {
        // Container tiles (chest, furnace) announce through the WorldEdit
        // route as well: the UpdateBlockPacket (live grid id+meta,
        // FLAG_ALL_PRIORITY) is what auto-creates the client's block
        // actor — a BlockEntityData alone can only refresh an actor the
        // viewer already holds. Both ride the chunk stream, block update
        // first.
        if (tile::tileNeedsActorAnnounce(&t))
            targets[i]->sendTileBlockUpdate(tx, ty, tz);
        targets[i]->sendBlockEntityData(tx, ty, tz, t, targets[i]);
    }
    if (overflow) {
        size_t seen = 0;
        for (auto& pl : players) {
            if (!pl || pl->isPendingRemoval() || !pl->spawned() || pl->getWorld() != this)
                continue;
            if (!pl->canSeeBlock(cx, cz) || !pl->isChunkLoaded(cx, cz))
                continue;
            if (seen++ >= kDirectTargets) {
                // Same WorldEdit-route announce the direct targets got.
                if (tile::tileNeedsActorAnnounce(&t))
                    pl->sendTileBlockUpdate(tx, ty, tz);
                pl->sendBlockEntityData(tx, ty, tz, t, pl.get());
            }
        }
    }
}

// Above this many changed cells one chunk carries, a whole-chunk re-send
// beats the per-block packets on the wire: one FullChunkDataPacket carries
// 4096 cells, so a dense fill replaces ~4k UpdateBlockPackets per viewer
// with a single (already compressed) chunk payload.
static constexpr size_t kFillChunkResendCells = 96;

// One changed cell inside its chunk (chunk-local coords + absolute y) —
// the refresh bookkeeping the bulk writers share.
struct TouchedCell {
    uint8_t lx, y, lz;
};
using TouchedMap = std::unordered_map<uint64_t, std::vector<TouchedCell>>;

// The viewer refresh shared by fillBlocks and setBlocks: dense chunks go
// out as one whole-chunk re-send per viewer (sendChunk flushes the queued
// light work first, so the re-streamed chunk also carries the relight the
// write queued), sparse chunks as one shared UpdateBlockPacket per cell.
static void refreshTouchedCells(World& w, const TouchedMap& touched) {
    const auto& players = cursestone::Server::getInstance().playersSnapshotRef();
    static constexpr size_t kDirectTargets = 96;
    Player* viewers[kDirectTargets];
    size_t nv = 0;
    bool overflow = false;
    for (auto& p : players) {
        if (!p || p->isPendingRemoval() || !p->spawned() || p->getWorld() != &w)
            continue;
        if (nv < kDirectTargets)
            viewers[nv++] = p.get();
        else
            overflow = true;
    }
    if (nv == 0 && !overflow)
        return; // nobody is watching — no wire traffic at all

    auto sendChunkResend = [&](Player& p, int32_t ccx, int32_t ccz) {
        if (!p.canSeeBlock(ccx, ccz))
            return;
        p.sendChunk(ccx, ccz);
    };

    for (auto& [key, cells] : touched) {
        int32_t ccx = (int32_t)(uint32_t)(key >> 32);
        int32_t ccz = (int32_t)(uint32_t)(key & 0xFFFFFFFFu);
        if (cells.size() > kFillChunkResendCells) {
            if (!overflow) {
                for (size_t i = 0; i < nv; ++i)
                    sendChunkResend(*viewers[i], ccx, ccz);
            } else {
                for (auto& p : players) {
                    if (!p || p->isPendingRemoval() || !p->spawned() ||
                        p->getWorld() != &w)
                        continue;
                    sendChunkResend(*p, ccx, ccz);
                }
            }
        } else {
            for (const TouchedCell& c : cells) {
                int32_t bx = (ccx << 4) + c.lx;
                int32_t bz = (ccz << 4) + c.lz;
                w.broadcastBlockUpdate(bx, c.y, bz);
            }
        }
    }
}

int32_t World::fillBlocks(int32_t x1, int32_t y1, int32_t z1, int32_t x2, int32_t y2,
                          int32_t z2, uint8_t id, uint8_t data) {
    // Canonical box: corners in any order, Y clamped into the world.
    int32_t min_x = std::min(x1, x2), max_x = std::max(x1, x2);
    int32_t min_y = std::max(std::min(y1, y2), 0);
    int32_t max_y = std::min(std::max(y1, y2), 255);
    int32_t min_z = std::min(z1, z2), max_z = std::max(z1, z2);
    if (max_y < min_y)
        return 0; // Fully clamped out of the world.

    const int64_t volume = (int64_t)(max_x - min_x + 1) * (int64_t)(max_y - min_y + 1) *
                           (int64_t)(max_z - min_z + 1);
    if (volume > FILL_MAX_VOLUME)
        return -1; // Refused: vanilla /fill cap.

    // Force every affected chunk resident once — the same contract the
    // single-block set has (the change never silently no-ops on cold
    // terrain). Synchronous getChunk, exactly like world.setBlock.
    for (int32_t cx = min_x >> 4; cx <= max_x >> 4; ++cx)
        for (int32_t cz = min_z >> 4; cz <= max_z >> 4; ++cz)
            chunks_.getChunk(cx, cz);

    // Changed cells grouped by chunk so the refresh pass can pick the
    // cheap per-block packets for lightly touched chunks and the
    // whole-chunk re-send for the dense ones.
    TouchedMap touched;
    int32_t written = 0;
    for (int32_t y = min_y; y <= max_y; ++y) {
        for (int32_t x = min_x; x <= max_x; ++x) {
            for (int32_t z = min_z; z <= max_z; ++z) {
                // No-op cells (same id AND data) are skipped: re-filling
                // the same area costs one read per cell, no relight, no
                // dirty chunks, no packets.
                if (getBlockId(x, y, z) == id && getBlockData(x, y, z) == data)
                    continue;
                // Bulk writes do not wake liquids (the per-cell neighbor
                // cascade on a 32k-cell fill would flood the capped block
                // tick scheduler); the boundary cells below still notify
                // their neighbors, and interior liquids settle through the
                // settled-liquid wake scan when the chunk re-streams.
                setBlock(x, y, z, id, data, /*notifyLiquid=*/false);
                touched[packChunkPos(x >> 4, z >> 4)].push_back(
                    {(uint8_t)(x & 15), (uint8_t)y, (uint8_t)(z & 15)});
                ++written;
            }
        }
    }
    if (written == 0)
        return 0;

    // Vanilla UPDATE_NEIGHBORS on the boundary of the box: the cells just
    // outside meet the new blocks (liquids flow against walls, sand above
    // a filled-in cell falls). Interior cells wake through the normal
    // settled-liquid scan instead.
    for (int32_t y = min_y; y <= max_y; ++y)
        for (int32_t x = min_x; x <= max_x; ++x)
            for (int32_t z = min_z; z <= max_z; ++z) {
                bool edge = (x == min_x || x == max_x || z == min_z || z == max_z ||
                             y == min_y || y == max_y);
                if (edge)
                    block::LiquidFlow::onBlockChanged(this, x, y, z);
            }

    refreshTouchedCells(*this, touched);
    return written;
}

int32_t World::setBlocks(const BlockWrite* writes, int32_t count) {
    if (count < 0 || count > FILL_MAX_VOLUME)
        return -1;
    if (count == 0 || !writes)
        return 0;

    TouchedMap touched;
    int32_t written = 0;
    for (int32_t i = 0; i < count; ++i) {
        const BlockWrite& b = writes[i];
        if (b.y < 0 || b.y > 255)
            continue; // outside the world entirely
        // Make the target chunk resident once — the same contract as
        // fillBlocks and world.setBlock: never a silent no-op on cold
        // terrain. getChunk on an already-resident chunk is a map hit.
        chunks_.getChunk(b.x >> 4, b.z >> 4);
        // No-op cells (same id AND data) are skipped: re-applying an undo
        // snapshot over unchanged terrain costs reads only.
        if (getBlockId(b.x, b.y, b.z) == b.id && getBlockData(b.x, b.y, b.z) == b.data)
            continue;
        // A cell list is surgical editing: every written cell meets its
        // neighbors like a normal placement (liquids flow against it,
        // sand above falls, torches pop).
        setBlock(b.x, b.y, b.z, b.id, b.data, /*notifyLiquid=*/true);
        touched[packChunkPos(b.x >> 4, b.z >> 4)].push_back(
            {(uint8_t)(b.x & 15), (uint8_t)b.y, (uint8_t)(b.z & 15)});
        ++written;
    }
    if (written == 0)
        return 0;

    refreshTouchedCells(*this, touched);
    return written;
}

int32_t World::readBlockRegion(int32_t x1, int32_t y1, int32_t z1, int32_t x2, int32_t y2,
                               int32_t z2, std::vector<uint8_t>& out) {
    // Canonical box: corners in any order, Y clamped into the world —
    // the exact normalization fillBlocks applies, so a read taken before
    // a fill covers the same cells the fill writes.
    int32_t min_x = std::min(x1, x2), max_x = std::max(x1, x2);
    int32_t min_y = std::max(std::min(y1, y2), 0);
    int32_t max_y = std::min(std::max(y1, y2), 255);
    int32_t min_z = std::min(z1, z2), max_z = std::max(z1, z2);
    if (max_y < min_y)
        return 0;
    const int64_t volume = (int64_t)(max_x - min_x + 1) * (int64_t)(max_y - min_y + 1) *
                           (int64_t)(max_z - min_z + 1);
    if (volume > FILL_MAX_VOLUME)
        return -1;

    // Cold chunks are made resident first: a snapshot taken before a
    // fill must see the real terrain, never phantom air (getBlockId on
    // an unloaded chunk answers 0, and undoing that would carve holes).
    for (int32_t cx = min_x >> 4; cx <= max_x >> 4; ++cx)
        for (int32_t cz = min_z >> 4; cz <= max_z >> 4; ++cz)
            chunks_.getChunk(cx, cz);

    out.clear();
    out.reserve((size_t)volume * 2);
    for (int32_t y = min_y; y <= max_y; ++y)
        for (int32_t x = min_x; x <= max_x; ++x)
            for (int32_t z = min_z; z <= max_z; ++z) {
                out.push_back(getBlockId(x, y, z));
                out.push_back(getBlockData(x, y, z));
            }
    return (int32_t)volume;
}

void World::checkSleep() {
    auto& srv = cursestone::Server::getInstance();
    const auto& players = srv.playersSnapshotRef();
    if (players.empty())
        return;

    bool resetTime = true;
    for (auto& p : players) {
        if (!p || p->isPendingRemoval())
            continue; // quitting players don't count
        if (p->getWorld() != this)
            continue; // other levels don't vote here
        if (!p->isSleeping()) {
            resetTime = false;
            break;
        }
    }

    if (!resetTime)
        return;

    int32_t time = cfg_.time % TIME_FULL;
    if (time >= TIME_NIGHT && time < TIME_SUNRISE) {
        // Jump to the next morning (next multiple of TIME_FULL).
        cfg_.time = cfg_.time + TIME_FULL - time;

        for (auto& p : players) {
            if (!p)
                continue;
            if (p->getWorld() != this)
                continue;
            if (p->isSleeping())
                p->stopSleep();
        }

        // Morning lands on every viewer of this world through the same
        // single-pass scoped broadcast every other time change uses.
        broadcastTimeSync();

        utils::MainLogger::get().info("[SLEEP] Everyone is asleep in \"" + cfg_.name +
                                      "\" — time skipped to morning (" +
                                      std::to_string(cfg_.time % TIME_FULL) + ")");
    }
}

// Whether the block id carries an entity collision volume. The
// movement collision cubes run on this same table, so block placement
// refuses exactly the cells an entity could not share.
bool World::entityCollidable(uint8_t id) {
    switch (id) {
    case block::AIR:
    case block::FLOWING_WATER:
    case block::WATER:
    case block::FLOWING_LAVA:
    case block::LAVA:
    case block::FIRE:
    case block::COBWEB:
    case block::SAPLING:
    case block::TALL_GRASS:
    case block::DEAD_BUSH:
    case block::FLOWER_YELLOW:
    case block::FLOWER_RED:
    case block::BROWN_MUSHROOM:
    case block::RED_MUSHROOM:
    case block::TORCH:
    case block::REDSTONE_TORCH_ON:
    case block::REDSTONE_WIRE:
    case block::LEVER:
    case block::RAIL:
    case block::POWERED_RAIL:
    case block::DETECTOR_RAIL:
    case block::WHITE_CARPET:
    case block::SNOW_LAYER:
    case block::LILY_PAD:
    case block::VINE:
    case block::SUGARCANE:
    case block::NETHER_PORTAL:
        return false;
    default:
        return true;
    }
}

namespace {

constexpr double kItemGravity = 0.04;  // item entity gravity
constexpr double kItemDrag = 0.02;     // item entity drag
constexpr double kBlockFriction = 0.6; // Block::getFrictionFactor()

// the block solidity table — see the forward declaration above.
bool dropBlockSolid(uint8_t id) {
    return World::entityCollidable(id);
}

bool fallableBlockId(uint8_t id) {
    switch (id) {
    case block::SAND:   // 12 — also red sand via meta 1
    case block::GRAVEL: // 13
    case block::ANVIL:  // 145 — direction bits 0x03, damage 0x0c
        return true;
    default:
        return false;
    }
}

bool liquidForFalling(uint8_t id) {
    switch (id) {
    case block::FLOWING_WATER:
    case block::WATER:
    case block::FLOWING_LAVA:
    case block::LAVA:
        return true;
    default:
        return false;
    }
}

void sendToChunkViewers(World* w, int32_t cx, int32_t cz,
                        const std::shared_ptr<network::protocol::DataPacket>& pk) {
    for (auto& p : cursestone::Server::getInstance().playersSnapshotRef()) {
        if (!p || !p->spawned())
            continue;
        if (p->getWorld() != w)
            continue; // Same world.
        if (!p->canSeeBlock(cx, cz))
            continue;
        p->sendPacket(pk);
    }
}

void sendRemoveEntity(World* w, int64_t eid) {
    auto rm = std::make_shared<network::protocol::RemoveEntityPacket>();
    rm->eid = eid;
    for (auto& p : cursestone::Server::getInstance().playersSnapshotRef()) {
        if (!p || !p->spawned())
            continue;
        if (p->getWorld() != w)
            continue;
        p->sendPacket(rm);
    }
}

void anvilLandingEffects(World* w, int32_t bx, int32_t by, int32_t bz, float fall_distance) {
    auto snd = std::make_shared<network::protocol::LevelEventPacket>();
    snd->evid = 1022; // EVENT_SOUND_ANVIL_FALL (protocol 84)
    snd->x = (float)bx + 0.5f;
    snd->y = (float)by + 0.5f;
    snd->z = (float)bz + 0.5f;
    snd->data = 0;
    sendToChunkViewers(w, bx >> 4, bz >> 4, snd);

    float dmg = (fall_distance - 1.0f) * 2.0f;
    if (dmg > 40.0f)
        dmg = 40.0f;
    if (dmg <= 0.0f)
        return;

    double minx = (double)bx + 0.5 - 0.49 - 0.1, maxx = (double)bx + 0.5 + 0.49 + 0.1;
    double miny = (double)by - 0.1, maxy = (double)by + 0.98 + 0.1;
    double minz = (double)bz + 0.5 - 0.49 - 0.1, maxz = (double)bz + 0.5 + 0.49 + 0.1;
    for (auto& p : cursestone::Server::getInstance().playersSnapshotRef()) {
        if (!p || !p->spawned() || p->isDead() || p->isPendingRemoval())
            continue;
        if (p->getWorld() != w)
            continue;
        const math::Vector3& pp = p->getNextPosition();
        // Player AABB: [x±0.3, y .. y+1.8, z±0.3] (Human dimensions).
        if (pp.x + 0.3 <= minx || pp.x - 0.3 >= maxx)
            continue;
        if (pp.y + 1.8 <= miny || pp.y >= maxy)
            continue;
        if (pp.z + 0.3 <= minz || pp.z - 0.3 >= maxz)
            continue;
        p->damage(dmg, event::entity::DamageCause::FALL);
    }
}

} // namespace

void sendUpdateBlock(World* w, int32_t x, int32_t y, int32_t z, uint8_t id, uint8_t data) {
    // Queue for the end-of-tick flush instead of sending per write: the
    // last write to a cell wins (the reference Level::changedBlocks
    // dedup), and World::tick sends one packet per distinct changed cell.
    for (PendingBlockUpdate& u : g_pendingBlockUpdates) {
        if (u.world == w && u.x == x && u.y == y && u.z == z) {
            u.id = id;
            u.data = data;
            return;
        }
    }
    g_pendingBlockUpdates.push_back({w, x, y, z, id, data});
}

void World::tickDroppedItems(uint64_t current_tick) {
    std::vector<DroppedItem*> snapshot;
    {
        std::lock_guard<std::mutex> lk(dropped_items_mtx_);
        snapshot.reserve(dropped_items_.size());
        for (auto& [_, di] : dropped_items_) {
            if (di && !di->taken)
                snapshot.push_back(di.get());
        }
    }
    if (snapshot.empty())
        return;

    (void)current_tick;

    for (DroppedItem* di : snapshot) {
        int item_cx = (int)std::floor(di->x) >> 4;
        int item_cz = (int)std::floor(di->z) >> 4;
        if (chunks_.getChunkIfLoaded(item_cx, item_cz) == nullptr)
            continue;
        if (di->y < 0.0 || di->y > 255.0)
            continue;

        // pickupDelay -= tickDiff (never above 32767 = infinite).
        if (di->pickup_delay_ticks > 0 && di->pickup_delay_ticks < 32767) {
            --di->pickup_delay_ticks;
        }

        di->vy -= kItemGravity;

        // The water current: gravity stays the free-fall value inside
        // water (the reference Item entity runs the plain gravity tick
        // through pools, with no buoyancy), and the flowing column pushes
        // the drop along its surface flow direction, so the stream carries
        // items at every depth of the column.
        {
            const int wi = (int)std::floor(di->x);
            const int wj = (int)std::floor(di->y);
            const int wk = (int)std::floor(di->z);
            const uint8_t in = getBlockId(wi, wj, wk);
            if (block::LiquidFlow::isWaterId(in)) {
                const mcp_vector3_t flow =
                    block::LiquidFlow::flowDirection(this, wi, wj, wk);
                di->vx += flow.x * 0.04;
                di->vz += flow.z * 0.04;
            }
        }

        {
            int i = (int)std::floor(di->x);
            int j = (int)std::floor(di->y);
            int k = (int)std::floor(di->z);
            double diffX = di->x - i, diffY = di->y - j, diffZ = di->z - k;
            if (dropBlockSolid(getBlockId(i, j, k))) {
                bool f0 = !dropBlockSolid(getBlockId(i - 1, j, k));
                bool f1 = !dropBlockSolid(getBlockId(i + 1, j, k));
                bool f2 = !dropBlockSolid(getBlockId(i, j - 1, k));
                bool f3 = !dropBlockSolid(getBlockId(i, j + 1, k));
                bool f4 = !dropBlockSolid(getBlockId(i, j, k - 1));
                bool f5 = !dropBlockSolid(getBlockId(i, j, k + 1));

                int direction = -1;
                double limit = 9999;
                if (f0) {
                    limit = diffX;
                    direction = 0;
                }
                if (f1 && 1 - diffX < limit) {
                    limit = 1 - diffX;
                    direction = 1;
                }
                if (f2 && diffY < limit) {
                    limit = diffY;
                    direction = 2;
                }
                if (f3 && 1 - diffY < limit) {
                    limit = 1 - diffY;
                    direction = 3;
                }
                if (f4 && diffZ < limit) {
                    limit = diffZ;
                    direction = 4;
                }
                if (f5 && 1 - diffZ < limit) {
                    direction = 5;
                }

                double force = (double)std::rand() / (double)RAND_MAX * 0.2 + 0.1;
                switch (direction) {
                case 0:
                    di->vx = -force;
                    break;
                case 1:
                    di->vx = force;
                    break;
                case 2:
                    di->vy = -force;
                    break;
                case 3:
                    di->vy = force;
                    break;
                case 4:
                    di->vz = -force;
                    break;
                case 5:
                    di->vz = force;
                    break;
                default:
                    break;
                }
            }
        }

        // No magnet pull: vanilla item entities are only moved by physics
        // and get collected through the pickup volume overlap. Pulling
        // items toward players made them hop in place at the pickup
        // boundary (attraction acted on the ground only, aimed above the
        // item, and outranged the pickup volume) — the "trembling drop".

        const double movX = di->vx, movY = di->vy, movZ = di->vz;
        {
            mcp_aabb_t bb =
                mcp_aabb_make(di->x - kItemHalfW, di->y, di->z - kItemHalfW, di->x + kItemHalfW,
                              di->y + kItemHeight, di->z + kItemHalfW);

            mcp_aabb_t lookup = mcp_aabb_clone_move(bb, movX, movY, movZ);
            const std::vector<physics::BlockBox> boxes = collisionBoxes(lookup);

            physics::MotionResult res = physics::sweep(bb, mcp_v3(movX, movY, movZ), boxes);
            di->x += res.motion.x;
            di->y += res.motion.y;
            di->z += res.motion.z;

            di->on_ground = res.on_ground;
            if (res.clipped_x)
                di->vx = 0;
            if (res.clipped_y)
                di->vy = 0;
            if (res.clipped_z)
                di->vz = 0;
        }

        double friction = 1.0 - kItemDrag;
        if (di->on_ground && (std::fabs(di->vx) > 0.00001 || std::fabs(di->vz) > 0.00001)) {
            friction = kBlockFriction * friction;
        }
        di->vx *= friction;
        di->vy *= 1.0 - kItemDrag;
        di->vz *= friction;
        if (di->on_ground)
            di->vy *= -0.5;
    }

    // Position/motion broadcast pass. The era reference lets item entities
    // run their movement update only on ticks divisible by five
    // (Item::onUpdate: "if($currentTick % 5 == 0) $this->updateMovement();"),
    // and Entity::updateMovement() then broadcasts MoveEntityPacket once the
    // entity moved more than 0.2 blocks (diffPosition > 0.04) and
    // SetEntityMotionPacket once the motion changed more than 0.05
    // (diffMotion > 0.0025) or settled back to rest after a nonzero drift
    // (diffMotion > 0.0001 with a motion length squared <= 0.0001). Clients
    // dead-reckon from the last SetEntityMotion between broadcasts, so a
    // falling or bouncing item stays smooth without a packet per tick.
    if (current_tick % 5 == 0) {
        for (DroppedItem* di : snapshot) {
            double dx = di->x - di->lx, dy = di->y - di->ly, dz = di->z - di->lz;
            bool moved = dx * dx + dy * dy + dz * dz > 0.04; // 0.2^2.

            double mdx = di->vx - di->lmx, mdy = di->vy - di->lmy, mdz = di->vz - di->lmz;
            double diff_motion = mdx * mdx + mdy * mdy + mdz * mdz;
            double motion_sq = di->vx * di->vx + di->vy * di->vy + di->vz * di->vz;
            bool motion_changed =
                diff_motion > 0.0025 || // 0.05^2.
                (diff_motion > 0.0001 && motion_sq <= 0.0001);

            if (!moved && !motion_changed)
                continue;

            di->lx = di->x;
            di->ly = di->y;
            di->lz = di->z;
            di->lmx = di->vx;
            di->lmy = di->vy;
            di->lmz = di->vz;

            int32_t pk_cx = (int32_t)std::floor(di->x) >> 4;
            int32_t pk_cz = (int32_t)std::floor(di->z) >> 4;

            if (moved) {
                auto pk = std::make_shared<network::protocol::MoveEntityPacket>();
                pk->eid = di->eid;
                pk->x = (float)di->x;
                pk->y = (float)di->y;
                pk->z = (float)di->z;
                sendToChunkViewers(this, pk_cx, pk_cz, pk);
            }

            if (motion_changed) {
                auto mk = std::make_shared<network::protocol::SetEntityMotionPacket>();
                mk->entities.push_back({di->eid, (float)di->vx, (float)di->vy, (float)di->vz});
                sendToChunkViewers(this, pk_cx, pk_cz, mk);
            }
        }
    }
}

size_t World::collectDroppedItems(uint64_t current_tick) {
    constexpr uint64_t DESPAWN_TICKS = 6000; // 5 min at 20 TPS — vanilla EntityItem lifetime

    std::vector<int64_t> expired;
    {
        std::lock_guard<std::mutex> lk(dropped_items_mtx_);
        for (auto it = dropped_items_.begin(); it != dropped_items_.end();) {
            if (!it->second) {
                it = dropped_items_.erase(it);
                continue;
            }
            if (!it->second->taken && current_tick - it->second->spawn_tick >= DESPAWN_TICKS) {
                expired.push_back(it->first);
                it = dropped_items_.erase(it);
            } else {
                ++it;
            }
        }
    }
    if (!expired.empty()) {
        auto rm = std::make_shared<network::protocol::RemoveEntityPacket>();
        // One packet per eid — RemoveEntityPacket carries one entity ID.
        for (size_t i = 0; i < expired.size(); ++i) {
            if (i > 0)
                rm = std::make_shared<network::protocol::RemoveEntityPacket>();
            rm->eid = expired[i];
            for (auto& p : Server::getInstance().playersSnapshotRef()) {
                if (p && p->spawned() && p->getWorld() == this)
                    p->sendPacket(rm);
            }
        }
    }

    size_t removed = expired.size();
    {
        std::lock_guard<std::mutex> lk(dropped_items_mtx_);
        for (auto it = dropped_items_.begin(); it != dropped_items_.end();) {
            if (it->second && it->second->taken) {
                it = dropped_items_.erase(it);
                ++removed;
            } else {
                ++it;
            }
        }
    }
    return removed;
}

void World::addArrow(ArrowEntity a) {
    std::lock_guard<std::mutex> lk(arrows_mtx_);
    arrows_[a.eid] = std::make_unique<ArrowEntity>(std::move(a));
}

std::vector<ArrowEntity*> World::arrows() {
    std::vector<ArrowEntity*> out;
    std::lock_guard<std::mutex> lk(arrows_mtx_);
    out.reserve(arrows_.size());
    for (auto& [_, a] : arrows_) {
        if (a && !a->taken)
            out.push_back(a.get());
    }
    return out;
}

bool World::tryClaimArrow(int64_t eid) {
    std::lock_guard<std::mutex> lk(arrows_mtx_);
    auto it = arrows_.find(eid);
    if (it == arrows_.end() || !it->second)
        return false;
    if (it->second->taken)
        return false;
    it->second->taken = true;
    return true;
}

void World::broadcastLevelEvent(int16_t evid, float x, float y, float z,
                                int32_t data, int32_t cx, int32_t cz) {
    auto pk = std::make_shared<network::protocol::LevelEventPacket>();
    pk->evid = evid;
    pk->x = x;
    pk->y = y;
    pk->z = z;
    pk->data = data;
    for (auto& pl : Server::getInstance().playersSnapshotRef()) {
        if (!pl || !pl->spawned() || pl->isPendingRemoval() || pl->getWorld() != this)
            continue;
        if (!pl->canSeeBlock(cx, cz))
            continue;
        pl->sendPacket(pk);
    }
}

void World::addParticle(const particle::Particle& p) {
    const auto& pos = p.position();
    broadcastLevelEvent(
        (int16_t)(network::protocol::LevelEventPacket::EVENT_ADD_PARTICLE_MASK |
                  (p.networkId() & 0xFFF)),
        (float)pos.x, (float)pos.y, (float)pos.z, p.networkData(),
        (int32_t)std::floor(pos.x) >> 4, (int32_t)std::floor(pos.z) >> 4);
}

bool World::spawnParticle(int32_t type, float x, float y, float z, int32_t data) {
    if (!particle::isValidParticleType(type))
        return false;
    const auto id = (particle::ParticleId)type;
    // Per-family payload validation lives in each particle file; a payload
    // the client cannot render (an item break of an unknown item, terrain
    // of air) never reaches the wire.
    if (!particle::isAcceptableParticleData(id, data))
        return false;
    addParticle(particle::GenericParticle(id, Position{x, y, z}, data));
    return true;
}

bool World::spawnSplashParticles(float x, float y, float z, uint32_t rgb) {
    if (rgb > 0xFFFFFFu)
        return false;
    broadcastLevelEvent(network::protocol::LevelEventPacket::EVENT_PARTICLE_SPLASH, x, y, z,
                        (int32_t)(0xFF000000u | rgb), (int32_t)std::floor(x) >> 4,
                        (int32_t)std::floor(z) >> 4);
    return true;
}

void World::broadcastBlockParticles(int32_t bx, int32_t by, int32_t bz,
                                    uint8_t blockId, uint8_t blockData) {
    // The 1.1.x client reads the destroy payload as id in the low byte and
    // meta in bits 8..11 (reference DestroyBlockParticle).
    broadcastLevelEvent(network::protocol::LevelEventPacket::EVENT_PARTICLE_DESTROY,
                        (float)bx + 0.5f, (float)by + 0.5f, (float)bz + 0.5f,
                        ((int32_t)blockId & 0xFF) | ((int32_t)(blockData & 0x0F) << 8),
                        bx >> 4, bz >> 4);
}

void World::addSound(const sound::Sound& s) {
    const auto& pos = s.position();
    uint32_t id = s.id();
    if (id <= network::protocol::LevelSoundEventPacket::SOUND_UNDEFINED) {
        // The 1.1.x sound event channel: extraData carries the sound's
        // payload (the block id for placements) and pitch 1 is the client
        // default.
        broadcastLevelSoundEvent(
            (float)pos.x, (float)pos.y, (float)pos.z, (uint8_t)id,
            s.pitch() > 0.0f ? (int32_t)(s.pitch() + 0.5f) : 1, s.wireData());
        return;
    }
    broadcastLevelEvent((int16_t)id, (float)pos.x, (float)pos.y, (float)pos.z,
                        s.wireData(), (int32_t)std::floor(pos.x) >> 4,
                        (int32_t)std::floor(pos.z) >> 4);
}

void World::broadcastLevelSoundEvent(float x, float y, float z, uint8_t soundId,
                                     int32_t pitch, int32_t extraData) {
    auto pk = std::make_shared<network::protocol::LevelSoundEventPacket>();
    pk->sound = soundId;
    pk->x = x;
    pk->y = y;
    pk->z = z;
    pk->extraData = extraData;
    pk->pitch = pitch;
    int32_t cx = (int32_t)std::floor(x) >> 4;
    int32_t cz = (int32_t)std::floor(z) >> 4;
    for (auto& pl : Server::getInstance().playersSnapshotRef()) {
        if (!pl || !pl->spawned() || pl->isPendingRemoval() || pl->getWorld() != this)
            continue;
        if (!pl->canSeeBlock(cx, cz))
            continue;
        pl->sendPacket(pk);
    }
}

bool World::playSound(const std::string& sound, float x, float y, float z, float pitch) {
    const sound::SoundEntry* entry = sound::SoundCatalog::find(sound);
    if (!entry)
        return false;
    if (entry->id <= network::protocol::LevelSoundEventPacket::SOUND_UNDEFINED) {
        // Catalog names on the 1.1.x sound event channel play with no
        // payload; the channel's own int pitch replaces the *1000 packing.
        broadcastLevelSoundEvent(x, y, z, (uint8_t)entry->id,
                                 pitch > 0.0f ? (int32_t)(pitch + 0.5f) : 1);
        return true;
    }
    broadcastLevelEvent((int16_t)entry->id, x, y, z, (int32_t)(pitch * 1000.0f),
                        (int32_t)std::floor(x) >> 4, (int32_t)std::floor(z) >> 4);
    return true;
}

bool World::levelEvent(int16_t evid, float x, float y, float z, int32_t data) {
    broadcastLevelEvent(evid, x, y, z, data, (int32_t)std::floor(x) >> 4,
                        (int32_t)std::floor(z) >> 4);
    return true;
}

namespace {

// Despawns one floating text after its ttl. The world is matched by name —
// holding a World* here dangles when the world is unloaded during the
// delay — the same pattern LightningRemovalTask uses.
class FloatingTextRemovalTask : public scheduler::Task {
  public:
    FloatingTextRemovalTask(int64_t eid, std::string worldName)
        : eid_(eid), world_name_(std::move(worldName)) {
    }
    void onRun() override {
        World* w = Server::getInstance().getWorldByName(world_name_);
        if (w)
            w->removeFloatingText(eid_);
    }

  private:
    int64_t eid_;
    std::string world_name_; // Survives a world unload without dangling.
};

// Splits the legacy combined text into the era tag pair: the first
// '\n' line is the title, the rest the body. A text without '\n' is pure
// body (the carrier username falls back to it at wire time).
void splitFloatingText(const std::string& text, std::string& title,
                       std::string& body) {
    const size_t nl = text.find('\n');
    if (nl == std::string::npos) {
        title.clear();
        body = text;
    } else {
        title = text.substr(0, nl);
        body = text.substr(nl + 1);
    }
}

// Resolves one floating text pointer under the world lock. Pointer
// stability holds because only the main thread mutates the map (commands,
// scheduler tasks and tick() are all main-thread), so the entry behind
// the pointer cannot be erased between unlock and use.
particle::FloatingTextParticle* resolveFloatingText(
    std::unordered_map<int64_t, std::unique_ptr<particle::FloatingTextParticle>>& map,
    std::mutex& mtx, int64_t id) {
    std::lock_guard<std::mutex> lk(mtx);
    auto it = map.find(id);
    return it == map.end() ? nullptr : it->second.get();
}

// Resolves a follow target's feet position: players first (runtime ids
// come from the same allocator as carrier ids), then standing mobs.
// False means the target is gone and the tag has nothing to anchor on.
bool followTargetPos(int64_t target, double& tx, double& ty, double& tz) {
    const auto& players = Server::getInstance().playersSnapshotRef();
    for (const auto& p : players) {
        if (p && !p->isPendingRemoval() && p->runtimeId() == target) {
            const auto& pos = p->position();
            tx = pos.x;
            ty = pos.y;
            tz = pos.z;
            return true;
        }
    }
    return false;
}

} // namespace

int64_t World::spawnFloatingText(double x, double y, double z, std::string text,
                                 int32_t ttlTicks) {
    {
        std::lock_guard<std::mutex> lk(floating_texts_mtx_);
        if (floating_texts_.size() >= kMaxFloatingTexts)
            return -1;
    }
    std::string title, body;
    splitFloatingText(text, title, body);
    const int64_t eid = Server::getInstance().allocateEid();
    auto ft = std::make_unique<particle::FloatingTextParticle>(eid, x, y, z);
    // setContent() applies the era pair before the first viewer is
    // served, so the spawn face already carries the full tag.
    ft->setContent(std::move(title), std::move(body));
    ft->syncViewers(*this); // spawn to every player in render range now
    {
        std::lock_guard<std::mutex> lk(floating_texts_mtx_);
        floating_texts_.emplace(eid, std::move(ft));
    }
    if (ttlTicks > 0) {
        scheduler::ServerScheduler::get().scheduleSync(
            std::make_shared<FloatingTextRemovalTask>(eid, name()), ttlTicks);
    }
    return eid;
}

bool World::moveFloatingText(int64_t id, double x, double y, double z) {
    particle::FloatingTextParticle* ft =
        resolveFloatingText(floating_texts_, floating_texts_mtx_, id);
    if (!ft)
        return false;
    ft->setPosition(x, y, z);
    return true;
}

bool World::setFloatingText(int64_t id, std::string text) {
    particle::FloatingTextParticle* ft =
        resolveFloatingText(floating_texts_, floating_texts_mtx_, id);
    if (!ft)
        return false;
    std::string title, body;
    splitFloatingText(text, title, body);
    ft->setContent(std::move(title), std::move(body));
    return true;
}

bool World::setFloatingTextTitle(int64_t id, std::string title) {
    particle::FloatingTextParticle* ft =
        resolveFloatingText(floating_texts_, floating_texts_mtx_, id);
    if (!ft)
        return false;
    ft->setTitle(std::move(title));
    return true;
}

bool World::setFloatingTextBody(int64_t id, std::string body) {
    particle::FloatingTextParticle* ft =
        resolveFloatingText(floating_texts_, floating_texts_mtx_, id);
    if (!ft)
        return false;
    ft->setText(std::move(body));
    return true;
}

bool World::setFloatingTextVisible(int64_t id, bool visible) {
    particle::FloatingTextParticle* ft =
        resolveFloatingText(floating_texts_, floating_texts_mtx_, id);
    if (!ft)
        return false;
    ft->setVisible(*this, visible);
    if (visible)
        ft->syncViewers(*this); // re-arm the audience now, not next second
    return true;
}

bool World::setFloatingTextFollow(int64_t id, int64_t targetEid) {
    particle::FloatingTextParticle* ft =
        resolveFloatingText(floating_texts_, floating_texts_mtx_, id);
    if (!ft)
        return false;
    ft->setFollowTarget(targetEid);
    {
        std::lock_guard<std::mutex> lk(floating_texts_mtx_);
        if (targetEid != 0)
            follow_texts_.insert(id);
        else
            follow_texts_.erase(id);
    }
    return true;
}

bool World::setFloatingTextFollowPlayer(int64_t id, const std::string& name) {
    const auto& players = Server::getInstance().playersSnapshotRef();
    for (const auto& p : players) {
        if (p && !p->isPendingRemoval() && p->getName() == name)
            return setFloatingTextFollow(id, p->runtimeId());
    }
    return false;
}

bool World::setFloatingTextViewers(int64_t id, std::vector<std::string> names) {
    particle::FloatingTextParticle* ft =
        resolveFloatingText(floating_texts_, floating_texts_mtx_, id);
    if (!ft)
        return false;
    ft->setAllowedViewers(*this, std::move(names));
    return true;
}

std::vector<World::FloatingTextSnapshot> World::floatingTexts() const {
    std::lock_guard<std::mutex> lk(floating_texts_mtx_);
    std::vector<FloatingTextSnapshot> out;
    out.reserve(floating_texts_.size());
    for (const auto& [id, ft] : floating_texts_) {
        out.push_back(FloatingTextSnapshot{id, ft->x(), ft->y(), ft->z(),
                                           ft->combinedText(), ft->title(),
                                           ft->text(), ft->visible(),
                                           ft->followTarget(),
                                           ft->viewerCount()});
    }
    // Entity-id order keeps list queries deterministic across frames.
    std::sort(out.begin(), out.end(),
              [](const FloatingTextSnapshot& a, const FloatingTextSnapshot& b) {
                  return a.id < b.id;
              });
    return out;
}

bool World::floatingText(int64_t id, FloatingTextSnapshot& out) const {
    std::lock_guard<std::mutex> lk(floating_texts_mtx_);
    auto it = floating_texts_.find(id);
    if (it == floating_texts_.end())
        return false;
    const particle::FloatingTextParticle* ft = it->second.get();
    out = FloatingTextSnapshot{id,          ft->x(),        ft->y(),
                               ft->z(),     ft->combinedText(), ft->title(),
                               ft->text(),  ft->visible(),  ft->followTarget(),
                               ft->viewerCount()};
    return true;
}

bool World::removeFloatingText(int64_t id) {
    std::unique_ptr<particle::FloatingTextParticle> ft;
    {
        std::lock_guard<std::mutex> lk(floating_texts_mtx_);
        auto it = floating_texts_.find(id);
        if (it == floating_texts_.end())
            return false;
        ft = std::move(it->second);
        floating_texts_.erase(it);
        follow_texts_.erase(id);
    }
    // Off the map already: close() despawns every line from the world
    // audience before the particle is destroyed.
    ft->close(*this);
    return true;
}

void World::tickFloatingTexts(uint64_t current_tick) {
    if (current_tick % particle::FloatingTextParticle::kViewerSyncTicks != 0)
        return;
    std::vector<particle::FloatingTextParticle*> texts;
    {
        std::lock_guard<std::mutex> lk(floating_texts_mtx_);
        if (floating_texts_.empty())
            return;
        texts.reserve(floating_texts_.size());
        for (const auto& [_, ft] : floating_texts_)
            texts.push_back(ft.get());
    }
    // Packet sends happen off the world mutex — the same pattern the
    // spawn/move/remove paths use.
    for (particle::FloatingTextParticle* ft : texts)
        ft->syncViewers(*this);
}

void World::tickFollowTexts(uint64_t) {
    if (follow_texts_.empty())
        return; // the steady state: no follow tag, zero work per tick
    // Snapshot the follow-mode ids under the lock; the texts themselves
    // resolve and move off the mutex like every other floating text call.
    std::vector<int64_t> ids;
    {
        std::lock_guard<std::mutex> lk(floating_texts_mtx_);
        ids.reserve(follow_texts_.size());
        ids.assign(follow_texts_.begin(), follow_texts_.end());
    }
    constexpr double kThrSq = (double)particle::FloatingTextParticle::kFollowThreshold *
                              (double)particle::FloatingTextParticle::kFollowThreshold;
    constexpr double kLift = (double)particle::FloatingTextParticle::kFollowLift;
    std::vector<int64_t> orphaned;
    for (int64_t id : ids) {
        particle::FloatingTextParticle* ft =
            resolveFloatingText(floating_texts_, floating_texts_mtx_, id);
        if (!ft)
            continue;
        double tx, ty, tz;
        if (!followTargetPos(ft->followTarget(), tx, ty, tz)) {
            orphaned.push_back(id); // target despawned: the tag goes too
            continue;
        }
        const double lx = tx, ly = ty + kLift, lz = tz;
        const double dx = lx - ft->x(), dy = ly - ft->y(), dz = lz - ft->z();
        if (dx * dx + dy * dy + dz * dz > kThrSq)
            ft->setPosition(lx, ly, lz); // one shared move packet at most
    }
    // Orphan sweep after the pass: the removal path takes the lock itself.
    for (int64_t id : orphaned)
        removeFloatingText(id);
}

namespace {

// Builds the protocol-84 AddEntityPacket for one standing mob: feet
// position, zero velocity, and the NoAI metadata byte (the same property
// the floating-text carrier uses) — the client never applies movement
// of its own to the model, which is exactly the "spawns and stands
// there" contract the mob registry advertises.
std::shared_ptr<network::protocol::AddEntityPacket> buildMobAddPacket(
    int64_t eid, int32_t type, double x, double y, double z, float yaw, float pitch) {
    auto add = std::make_shared<network::protocol::AddEntityPacket>();
    add->eid = eid;
    add->type = type;
    add->x = (float)x;
    add->y = (float)y;
    add->z = (float)z;
    add->speedX = add->speedY = add->speedZ = 0.0f;
    add->yaw = yaw;
    add->pitch = pitch;
    using Meta = network::protocol::SetEntityDataPacket;
    Meta::Entry no_ai;
    no_ai.index = Meta::PROP_NO_AI;
    no_ai.type = Meta::TYPE_BYTE;
    no_ai.ival = 1;
    add->metadata.push_back(no_ai);
    // Define the pose keys the client models read, so every later
    // SetEntityData update lands on an existing DataItem (the client's
    // SynchedEntityData::getInt8 answers 0 for a missing key, so these
    // also pin the resting pose). Skeleton key 5 = bow-draw charging,
    // creeper key 16 = the vanilla DATA_SWELL_DIR define, at the vanilla
    // -1 default: the client steps its own swell progress by this
    // direction byte, and a defuse direction lets the progress drain.
    if (type == entity::EntityTypeId::SKELETON ||
        type == entity::EntityTypeId::STRAY) {
        Meta::Entry charging;
        charging.index = Meta::PROP_MOB_CHARGING;
        charging.type = Meta::TYPE_BYTE;
        charging.ival = 0;
        add->metadata.push_back(charging);
    } else if (type == entity::EntityTypeId::CREEPER) {
        Meta::Entry swell;
        swell.index = Meta::PROP_SWELL_DIR;
        swell.type = Meta::TYPE_BYTE;
        swell.ival = -1;
        add->metadata.push_back(swell);
    }
    return add;
}

// sendMobGroundSettle — resolves the client copy's grounded state for a
// NoAI mob. The 0.15.10 client runs no entity physics for NoAI bodies, so
// its own "standing on the ground" state never resolves, and the chicken
// wing animation — which reads exactly that state — flaps forever for a
// mob the server keeps standing (the MC-94462 family). Two packets give
// the copy the landing event a naturally-spawned mob reports:
//   1. a one-tick landing motion (the same downward velocity a mob that
//      just settled carries), and
//   2. an immediate position echo that zeroes the copy's velocity again,
//      so the nudge can never dead-reckon into a visible dip.
// Both ride the mob motion/move packets the wire already uses for
// knockback — no new traffic class, and the packets carry the position
// the server already holds, so the sequence is always consistent.
//
// Player-form bodies (HumanNpc) must NOT receive this settle: a remote
// player copy on the 0.15.10 client is server-driven and the -0.078/tick
// landing motion drags it under the ground instead of settling it (real
// players never receive a settle either — their spawn face is exactly the
// player-list ADD + AddPlayerPacket this settle would corrupt). The
// NoAI metadata flag already freezes the client copy, so there is no
// grounded state left to resolve.
void sendMobGroundSettle(World* w, int64_t eid, int32_t cx, int32_t cz,
                         double x, double y, double z, float yaw, float head_yaw,
                         float pitch, bool player_form = false) {
    if (player_form)
        return;
    auto settle = std::make_shared<network::protocol::SetEntityMotionPacket>();
    settle->entities.push_back({eid, 0.0f, -0.078f, 0.0f});
    sendToChunkViewers(w, cx, cz, settle);

    auto echo = std::make_shared<network::protocol::MoveEntityPacket>();
    echo->eid = eid;
    echo->x = (float)x;
    echo->y = (float)y;
    echo->z = (float)z;
    echo->yaw = yaw;
    echo->headYaw = head_yaw;
    echo->pitch = pitch;
    sendToChunkViewers(w, cx, cz, echo);
}

// ---- F10 plugin entity wire helpers -------------------------------------

// Deterministic 16-byte uuid for a human body's player-list identity
// (the FloatingTextParticle carrier recipe with a different marker so a
// spawned human body and a floating-text carrier can never share a
// client skin-cache key).
void makeHumanBodyUuid(int64_t eid, std::array<uint8_t, 16>& out) {
    const uint64_t u = (uint64_t)eid;
    for (int i = 0; i < 8; ++i)
        out[(size_t)i] = (uint8_t)(u >> (56 - 8 * i));
    out[8] = 0xC5;
    out[9] = 0x4E; // "CN" marker (Curse NPC), floating text uses 0x53
    out[10] = 0x40; // version nibble 4
    out[11] = 0x80; // variant nibble 2
    const uint64_t tail = u * 0x9E3779B97F4A7C15ULL;
    for (int i = 0; i < 4; ++i)
        out[12 + (size_t)i] = (uint8_t)(tail >> (24 - 8 * i));
}

// The F10 metadata face every plugin entity spawns with: nametag (when the
// object carries one), show-nametag, NoAI, invisible and the leash holder
// that pins the client copy's state. On the 1.1.x table the nametag
// visibility, NoAI and silent switches are flag bits inside the LONG
// flags property, not standalone byte properties.
std::vector<network::protocol::SetEntityDataPacket::Entry>
buildPluginEntityMetadata(const entity::Entity& obj) {
    using Meta = network::protocol::SetEntityDataPacket;
    std::vector<Meta::Entry> meta;
    int64_t flags = 0;
    if (obj.invisible())
        flags |= (int64_t)1 << Meta::FLAG_BIT_INVISIBLE;
    if (!obj.getNameTag().empty())
        flags |= (int64_t)1 << 14 | (int64_t)1 << 15;
    if (obj.noAi())
        flags |= (int64_t)1 << Meta::PROP_NO_AI;
    Meta::Entry flagEntry;
    flagEntry.index = Meta::PROP_FLAGS;
    flagEntry.type = Meta::TYPE_LONG;
    flagEntry.ival = flags;
    meta.push_back(flagEntry);
    if (!obj.getNameTag().empty()) {
        Meta::Entry tag;
        tag.index = Meta::PROP_NAMETAG;
        tag.type = Meta::TYPE_STRING;
        tag.sval = obj.getNameTag();
        meta.push_back(tag);
    }
    Meta::Entry lead;
    lead.index = Meta::PROP_LEAD_HOLDER;
    lead.type = Meta::TYPE_LONG;
    lead.ival = -1;
    meta.push_back(lead);
    Meta::Entry scale;
    scale.index = Meta::PROP_SCALE;
    scale.type = Meta::TYPE_FLOAT;
    scale.fval = 1.0f;
    meta.push_back(scale);
    return meta;
}

// The skin blob a human body's player-list face may carry: the body's
// own when it has the exact size a 0.15.10 client parses (the
// login-decoded texture of a real player), the canonical default
// otherwise. An empty or odd-sized blob in the player-list ADD entry is
// exactly what kills the client - the era reference's own Human::spawnTo
// refused any skin under 64*32*4 bytes for that reason.
const std::string& humanWireSkin(const entity::Human* h) {
    if (h) {
        const std::string& sd = h->skinData();
        if (entity::Human::isWireSafeSkinSize(sd.size()))
            return sd;
    }
    return entity::Human::defaultSkinData();
}

// ---- Generic entity-object persistence ------------------------------------
//
// Human-body plugin entities (the registry's HumanNpc wire kind) are chunk
// state, exactly like vanilla mobs: their row rides the same per-chunk
// entity blob list the MobChunkCodec round-trips through the region files,
// so a chunk that leaves memory hands its bodies to the disk roster and a
// chunk that (re)enters brings them back - across zero-player stretches,
// world unload/reload and full server restarts. The row shape is the
// codec's own PersistedMob: ONE generic row serves vanilla records and
// object bodies, with the object fields riding optional tags (see the
// layout comment in MobChunkCodec.h). Other plugin-object kinds (Mob,
// Item) stay object-layer-owned - the plugin registered a factory and
// owns their whole lifecycle - so they never sit on disk and a restart
// can never duplicate a body the plugin re-spawns.
//
// The restore is generic too: a row whose type is a factory-bearing
// registry type rebuilds through that factory (the plugin's real subclass
// comes back), and every other human-body row rebuilds a plain
// entity::Human with the persisted nametag, skin pair, NoAI flag,
// position and rotation. Rows no registry answers (a plugin type whose
// plugin is not loaded, or the retired experimental "npc" marker) drop
// inside the codec — the retired specialized NPC storage was never a
// published feature and keeps no compatibility reader.
namespace {

// True when the body rides the player-list wire face: a remote player
// copy on the 0.15.10 client is server-driven - it must not receive the
// mob ground settle, it moves through MovePlayerPacket, and its spawn
// burst is the only one a player-list REMOVE can retire. Every mob-kind
// (AddEntityPacket) body answers false. The wire kind IS the decision:
// the registry presents a HumanNpc-kind body as a remote player copy and
// a Mob-kind body as one AddEntityPacket, so no per-object state
// participates.
bool isPlayerFormBody(const world::MobEntity& m,
                      const std::shared_ptr<entity::Entity>& obj) {
    (void)obj;
    return m.wire_kind == (uint8_t)registry::EntityWireKind::HumanNpc;
}

// Copies the record half (identity, geometry, health) of any world
// entity into a generic row. The record is the wire-position authority;
// callers read it under the mob lock.
void recordToRow(const MobEntity& m, PersistedMob* out) {
    out->type = m.type;
    out->x = m.x;
    out->y = m.y;
    out->z = m.z;
    out->yaw = m.yaw;
    out->pitch = m.pitch;
    out->head_yaw = m.head_yaw;
    out->health = m.health;
    out->max_health = m.max_health;
}

// Fills the object half of a human-body row (nametag, NoAI flag, custom
// skin pair) off the live body. The geometry half comes from the record
// the caller already copied under the mob lock.
void fillHumanBodyFields(const entity::Human& h, PersistedMob* out) {
    out->row_kind = kPersistedRowHumanBody;
    out->name_tag = h.getNameTag();
    out->no_ai = h.noAi();
    // Custom pair only: the default skin never rides disk (its absence
    // re-resolves to the same deterministic blob at restore). The wire
    // size check keeps a future setSkin with an odd blob from freezing
    // 16 KB of unusable texture into every save pass.
    if (!h.skinId().empty() && h.skinId() != entity::Human::defaultSkinId())
        out->skin_id = h.skinId();
    if (entity::Human::isWireSafeSkinSize(h.skinData().size()) &&
        h.skinData() != entity::Human::defaultSkinData())
        out->skin_data = h.skinData();
}

} // namespace

// The held-item + armor half of a human body's add face: one equipment
// packet when the body carries something (empty bodies send nothing - the
// client renders the default pose). Shared by every face a human body can
// ride, so held item and armor follow the body wherever the registry
// presents it.
void appendHumanEquipment(
    std::vector<std::shared_ptr<network::protocol::DataPacket>>& face,
    int64_t eid, const entity::Human* h) {
    using namespace cursestone::network::protocol;
    if (!h)
        return;
    const item::ItemStack held = h->heldItem();
    if (!held.isEmpty()) {
        auto eq = std::make_shared<MobEquipmentPacket>();
        eq->eid = eid;
        eq->itemId = (int16_t)held.id;
        eq->itemCount = (uint8_t)held.count;
        eq->itemDamage = (int16_t)held.meta;
        face.push_back(std::move(eq));
    }
    const item::ItemStack helm = h->armorAt(0);
    const item::ItemStack chest = h->armorAt(1);
    const item::ItemStack legs = h->armorAt(2);
    const item::ItemStack boots = h->armorAt(3);
    if (!helm.isEmpty() || !chest.isEmpty() || !legs.isEmpty() ||
        !boots.isEmpty()) {
        auto armor = std::make_shared<MobArmorEquipmentPacket>();
        armor->eid = eid;
        armor->helmetId = (int16_t)helm.id;
        armor->helmetCount = helm.isEmpty() ? 0 : (uint8_t)helm.count;
        armor->helmetDamage = (int16_t)helm.meta;
        armor->chestplateId = (int16_t)chest.id;
        armor->chestplateCount = chest.isEmpty() ? 0 : (uint8_t)chest.count;
        armor->chestplateDamage = (int16_t)chest.meta;
        armor->leggingsId = (int16_t)legs.id;
        armor->leggingsCount = legs.isEmpty() ? 0 : (uint8_t)legs.count;
        armor->leggingsDamage = (int16_t)legs.meta;
        armor->bootsId = (int16_t)boots.id;
        armor->bootsCount = boots.isEmpty() ? 0 : (uint8_t)boots.count;
        armor->bootsDamage = (int16_t)boots.meta;
        face.push_back(std::move(armor));
    }
}

// Builds the full add face of one plugin entity (or a vanilla record when
// @p obj is null, which is the caller's buildMobAddPacket shortcut). For
// HumanNpc bodies the face is the player-list ADD entry (name + skin) plus
// the AddPlayerPacket with the metadata; for Mob bodies one AddEntityPacket
// with the metadata (its model is the record's type - the generic way a
// human body wears a mob silhouette); for Item bodies the item-entity
// packet carrying the EntityItemDrop payload.
std::vector<std::shared_ptr<network::protocol::DataPacket>>
buildEntityAddFace(const world::MobEntity& m,
                    const std::shared_ptr<entity::Entity>& obj) {
    using namespace cursestone::network::protocol;
    std::vector<std::shared_ptr<DataPacket>> face;
    const auto kind = (registry::EntityWireKind)m.wire_kind;
    if (obj && kind == registry::EntityWireKind::HumanNpc) {
        std::array<uint8_t, 16> uuid{};
        makeHumanBodyUuid(m.eid, uuid);
        const entity::Human* h = dynamic_cast<const entity::Human*>(obj.get());
        // One read of the tag, one resolution of the skin pair. The wire
        // name is the sanitized one (the era player-list entry is a
        // single line; the full tag stays in the nametag metadata below)
        // and the skin is a blob the client can actually parse - the
        // 0.15.10 client dies on an empty or odd-sized one.
        const std::string wireName = entity::Human::wireName(obj->getNameTag());
        const std::string& skinData = humanWireSkin(h);
        const std::string& skinId =
            h && !h->skinId().empty() ? h->skinId() : entity::Human::defaultSkinId();
        auto list = std::make_shared<PlayerListPacket>();
        list->type = PlayerListPacket::TYPE_ADD;
        PlayerListPacket::Entry e;
        e.uuid = uuid;
        e.eid = m.eid;
        e.name = wireName;
        e.skinId = skinId;
        e.skinData = skinData;
        list->entries.push_back(std::move(e));
        face.push_back(list);

        auto add = std::make_shared<AddPlayerPacket>();
        add->uuid = uuid;
        add->username = wireName;
        add->eid = m.eid;
        add->x = (float)m.x;
        add->y = (float)m.y;
        add->z = (float)m.z;
        add->yaw = m.yaw;
        add->headYaw = m.head_yaw;
        add->pitch = m.pitch;
        // Held item rides the spawn packet's own slot fields (F10: the
        // Human-level held-item API reads the same stack back). Filled
        // BEFORE the packet moves into the face below.
        if (h) {
            const item::ItemStack held = h->heldItem();
            add->itemId = (int16_t)held.id;
            add->itemCount = held.isEmpty() ? 0 : (uint8_t)held.count;
            add->itemDamage = (int16_t)held.meta;
        }
        face.push_back(std::move(add));

        // AddPlayerPacket carries no metadata blob on protocol 84: the
        // metadata rides the SetEntityDataPacket that follows (the same
        // shape the floating-text carrier uses).
        auto meta = std::make_shared<SetEntityDataPacket>();
        meta->eid = m.eid;
        meta->entries = buildPluginEntityMetadata(*obj);
        face.push_back(std::move(meta));
        // Held item and armor ride the equipment packets after the
        // metadata (the same half every human face carries).
        appendHumanEquipment(face, m.eid, h);
        // The player-list entry leaves the tab list right after the spawn
        // burst: the ADD entry exists so the client can load the skin the
        // AddPlayerPacket copy renders from, and the REMOVE that follows a
        // spawned body only retires the list row (the entity stays, its
        // skin stays). This is the era spawn shape for NPC humans on
        // protocol 84 — ADD, AddPlayer, armor, REMOVE in one burst — so
        // an NPC keeps its body, nametag and skin while the player-list
        // interface stays players-only. The REMOVE must ride the same
        // face (never a fire-and-forget sweep): every re-add path —
        // initial spawn, chunk stream, cross-chunk resend, per-viewer
        // spawn — builds through this one builder, so each client that
        // receives the entry also receives its retirement.
        auto leave = std::make_shared<PlayerListPacket>();
        leave->type = PlayerListPacket::TYPE_REMOVE;
        PlayerListPacket::Entry out;
        out.uuid = uuid;
        leave->entries.push_back(std::move(out));
        face.push_back(std::move(leave));
        return face;
    }
    if (obj && kind == registry::EntityWireKind::Item) {
        const entity::EntityItemDrop* drop =
            dynamic_cast<const entity::EntityItemDrop*>(obj.get());
        auto add = std::make_shared<AddItemEntityPacket>();
        add->eid = m.eid;
        add->itemId = drop ? (int16_t)drop->itemId() : 0;
        add->itemCount = drop ? (uint8_t)drop->itemCount() : 1;
        add->itemDamage = drop ? (int16_t)drop->itemMeta() : 0;
        add->x = (float)m.x;
        add->y = (float)m.y;
        add->z = (float)m.z;
        face.push_back(std::move(add));
        return face;
    }
    // Mob shape (and any unclassed fallback). A Human body on this face
    // (a plugin wearing a mob silhouette through the generic creation
    // path) keeps its held item and armor - the same equipment half the
    // player-list face carries.
    auto add = std::make_shared<AddEntityPacket>();
    add->eid = m.eid;
    add->type = m.type;
    add->x = (float)m.x;
    add->y = (float)m.y;
    add->z = (float)m.z;
    add->speedX = add->speedY = add->speedZ = 0.0f;
    add->yaw = m.yaw;
    add->pitch = m.pitch;
    add->metadata = obj ? buildPluginEntityMetadata(*obj) : buildMobAddPacket(
        m.eid, m.type, m.x, m.y, m.z, m.yaw, m.pitch)->metadata;
    face.push_back(std::move(add));
    appendHumanEquipment(face, m.eid,
                         obj ? dynamic_cast<const entity::Human*>(obj.get())
                             : nullptr);
    return face;
}

// Sends the entity's add face to one viewer, remembering the eid so the
// chunk-stream resend dedup stays truthful.
void sendEntityAddTo(Player* viewer, const world::MobEntity& m,
                     const std::shared_ptr<entity::Entity>& obj) {
    if (!viewer || !viewer->spawned())
        return;
    for (const auto& pk : buildEntityAddFace(m, obj))
        viewer->sendPacket(pk);
}

} // namespace

int64_t World::spawnMob(int32_t type, double x, double y, double z, float yaw,
                        float pitch, float head_yaw) {
    if (y < 0.0 || y > 255.0)
        return -1;
    // F10: registry factories come first — a plugin-built type spawns
    // through its factory even though the vanilla EntityTypes table does
    // not know the id. The object layer (spawnEntityObject) owns the
    // rest: spawn event, cap, record, wire face and viewer resends.
    {
        const registry::EntityTypeInfo* reg =
            registry::PluginRegistries::get().findEntityType(type);
        if (reg && reg->factory) {
            auto obj = reg->factory(this);
            if (!obj)
                return -1; // a factory that builds nothing spawns nothing
            return spawnEntityObject(std::move(obj), type, reg->kind, x, y, z, yaw, pitch);
        }
    }
    if (!entity::isValidMobType(type))
        return -1;
    if (head_yaw <= kHeadYawFollowBody)
        head_yaw = yaw; // Sentinel: the head rides the body yaw.
    {
        std::lock_guard<std::mutex> lk(mobs_mtx_);
        if (mobs_.size() >= cfg_.max_mobs)
            return -1;
    }
    // Cancellable spawn (F4): the record and its packets never exist when
    // a listener refuses the spawn.
    {
        event::entity::EntitySpawnEvent ev(cfg_.name, type, x, y, z, "plugin");
        event::EventManager::get().call(ev);
        if (ev.isCancelled())
            return -1;
    }
    const int32_t cx = (int32_t)std::floor(x) >> 4;
    const int32_t cz = (int32_t)std::floor(z) >> 4;
    // The mob's cell must exist on the server: forcing the chunk resident
    // keeps a plugin spawn in generated-but-unloaded terrain from
    // becoming a silent no-op (the same rule world.setBlock follows).
    chunks_.getChunk(cx, cz);

    const int64_t eid = Server::getInstance().allocateEid();
    auto record = std::make_unique<MobEntity>();
    record->eid = eid;
    record->type = type;
    record->x = x;
    record->y = y;
    record->z = z;
    record->yaw = yaw;
    record->head_yaw = head_yaw;
    record->pitch = pitch;
    record->cx = cx;
    record->cz = cz;
    // Vanilla-shaped combat state: the registry's era table seeds both
    // the ceiling and the current health.
    record->max_health = entity::mobMaxHealth(type);
    record->health = record->max_health;
    {
        std::lock_guard<std::mutex> lk(mobs_mtx_);
        mobs_.emplace(eid, std::move(record));
        mobs_by_chunk_[packChunkPos(cx, cz)].push_back(eid);
        markMobsDirtyLocked(cx, cz);
    }

    sendToChunkViewers(this, cx, cz,
                       buildMobAddPacket(eid, type, x, y, z, yaw, pitch));
    // The grounded-state settle rides the spawn: a NoAI body never
    // resolves its own "standing on ground" client-side, which is what
    // the chicken wing animation reads (see sendMobGroundSettle).
    sendMobGroundSettle(this, eid, cx, cz, x, y, z, yaw, head_yaw, pitch);
    return eid;
}

bool World::moveMob(int64_t id, double x, double y, double z, float yaw, float pitch,
                    float head_yaw) {
    if (head_yaw <= kHeadYawFollowBody)
        head_yaw = yaw; // Sentinel: the head rides the body yaw.
    int32_t old_cx = 0, old_cz = 0, new_cx = 0, new_cz = 0, mob_type = 0;
    bool crossed = false;
    // Cancellable reposition (F4): standing mobs move only through this
    // path, so every moveMob is the entity-teleport moment. Probed before
    // the record lock: the event must not run under mobs_mtx_.
    {
        double fromX = 0.0, fromY = 0.0, fromZ = 0.0;
        {
            std::lock_guard<std::mutex> lk(mobs_mtx_);
            auto it = mobs_.find(id);
            if (it != mobs_.end() && it->second) {
                fromX = it->second->x;
                fromY = it->second->y;
                fromZ = it->second->z;
                mob_type = it->second->type;
            }
        }
        event::entity::EntityTeleportEvent ev(id, mob_type, fromX, fromY, fromZ, x, y, z);
        event::EventManager::get().call(ev);
        if (ev.isCancelled())
            return false;
    }
    {
        std::lock_guard<std::mutex> lk(mobs_mtx_);
        auto it = mobs_.find(id);
        if (it == mobs_.end() || !it->second)
            return false;
        if (y < 0.0 || y > 255.0)
            return false;
        MobEntity* m = it->second.get();
        mob_type = m->type;
        old_cx = m->cx;
        old_cz = m->cz;
        new_cx = (int32_t)std::floor(x) >> 4;
        new_cz = (int32_t)std::floor(z) >> 4;
        m->x = x;
        m->y = y;
        m->z = z;
        m->yaw = yaw;
        m->head_yaw = head_yaw;
        m->pitch = pitch;
        if (old_cx != new_cx || old_cz != new_cz) {
            crossed = true;
            // Keep the chunk index in step with the position so the
            // resend stays O(mobs of the chunk).
            auto bucket = mobs_by_chunk_.find(packChunkPos(old_cx, old_cz));
            if (bucket != mobs_by_chunk_.end()) {
                auto& eids = bucket->second;
                eids.erase(std::remove(eids.begin(), eids.end(), id), eids.end());
                if (eids.empty())
                    mobs_by_chunk_.erase(bucket);
            }
            mobs_by_chunk_[packChunkPos(new_cx, new_cz)].push_back(id);
            m->cx = new_cx;
            m->cz = new_cz;
            // Both rosters changed: the old chunk must not resurrect the
            // departed body and the new one must not lose the arrival.
            markMobsDirtyLocked(old_cx, old_cz);
            markMobsDirtyLocked(new_cx, new_cz);
        } else {
            // Same chunk, new spot: the persisted list carries feet
            // positions, so an intra-chunk move is a roster change too.
            markMobsDirtyLocked(new_cx, new_cz);
        }
    }
    // Records exist only for resident chunks: a mob the AI or a plugin
    // walks across a chunk border pulls the destination resident (same
    // rule spawnMob follows), so its body can always be flushed when the
    // chunk saves or evicts.
    if (crossed)
        chunks_.getChunk(new_cx, new_cz);
    // F10: a player-shaped body follows the move through MovePlayerPacket
    // (the client's player mover ignores MoveEntityPacket for player-form
    // entities — the floating-text carrier rides the same rule); every
    // AddEntityPacket body rides the entity mover. The wire kind IS the
    // decision (see isPlayerFormBody), so one lock-hold read of the
    // record answers it — no object lookup, no nested mutex.
    bool player_form = false;
    {
        std::lock_guard<std::mutex> lk(mobs_mtx_);
        auto it = mobs_.find(id);
        if (it != mobs_.end() && it->second)
            player_form = isPlayerFormBody(*it->second, nullptr);
    }
    if (player_form) {
        auto mv = std::make_shared<network::protocol::MovePlayerPacket>();
        mv->eid = id;
        mv->x = (float)x;
        // The 0.15.10 player mover reads the packet Y as the eye position
        // (the same convention every player-body send follows — see
        // Player::sendPosition); the record carries feet, so the body
        // would land a full eye height under the target without the lift.
        mv->y = (float)(y + kEyeHeight);
        mv->z = (float)z;
        mv->yaw = head_yaw;  // the 0.15 player mover: yaw IS the head yaw
        mv->bodyYaw = yaw;
        mv->pitch = pitch;
        sendToChunkViewers(this, new_cx, new_cz, mv);
    } else {
        auto mv = std::make_shared<network::protocol::MoveEntityPacket>();
        mv->eid = id;
        mv->x = (float)x;
        mv->y = (float)y;
        mv->z = (float)z;
        mv->yaw = yaw;
        mv->headYaw = head_yaw;
        mv->pitch = pitch;
        sendToChunkViewers(this, new_cx, new_cz, mv);
    }

    // A moving mob can cross into a chunk a viewer already holds: those
    // viewers never re-stream the chunk, so without an explicit
    // AddEntity the mob would be invisible to them from then on. The
    // mirror case is the viewer left behind — it sees the old chunk but
    // not the new one, and every later MoveEntity targets the new
    // chunk's viewers only, so its copy would be a ghost forever. Both
    // sends dedup against the viewer's known-mob set, so re-crossings
    // and overlapping ranges cost nothing.
    if (crossed) {
        auto rm = std::make_shared<network::protocol::RemoveEntityPacket>();
        rm->eid = id;
        // F10: plugin bodies re-add through their real wire face (the
        // player-list + AddPlayerPacket shape for NPCs); vanilla records
        // keep the plain AddEntityPacket.
        std::shared_ptr<entity::Entity> obj = entityObject(id);
        for (auto& p : Server::getInstance().playersSnapshotRef()) {
            if (!p || !p->spawned() || p->isPendingRemoval() || p->getWorld() != this)
                continue;
            const bool seesNew = p->canSeeBlock(new_cx, new_cz);
            const bool seesOld = p->canSeeBlock(old_cx, old_cz);
            if (seesNew) {
                if (!p->knowsMob(id)) {
                    if (obj) {
                        const MobEntity* snap = mob(id);
                        if (snap) {
                            MobEntity copy = *snap;
                            sendEntityAddTo(p.get(), copy, obj);
                        }
                    } else {
                        p->sendPacket(buildMobAddPacket(id, mob_type, x, y, z, yaw, pitch));
                    }
                    p->rememberMob(id);
                }
            } else if (seesOld && p->knowsMob(id)) {
                p->forgetMob(id);
                p->sendPacket(rm);
            }
        }
    }
    // F10: mirror the move onto the object body so the plugin's own
    // position() / rotation() reads stay truthful after every moveMob.
    {
        std::lock_guard<std::mutex> lk(plugin_objs_mtx_);
        auto it = plugin_objects_.find(id);
        if (it != plugin_objects_.end() && it->second) {
            it->second->setPosition({x, y, z});
            it->second->setRotation(yaw, pitch);
        }
    }
    return true;
}

bool World::removeMob(int64_t id, const char* despawnCause) {
    int32_t despawnType = 0;
    bool npc_body = false;
    std::shared_ptr<entity::Entity> obj;
    {
        std::lock_guard<std::mutex> lk(mobs_mtx_);
        auto it = mobs_.find(id);
        if (it == mobs_.end())
            return false;
        if (it->second) {
            despawnType = it->second->type;
            npc_body = it->second->wire_kind == (uint8_t)registry::EntityWireKind::HumanNpc;
            if (it->second->death_tick != 0 && dying_mobs_ > 0)
                --dying_mobs_; // A dying record despawned before its window closed.
            auto bucket = mobs_by_chunk_.find(packChunkPos(it->second->cx, it->second->cz));
            if (bucket != mobs_by_chunk_.end()) {
                auto& eids = bucket->second;
                eids.erase(std::remove(eids.begin(), eids.end(), id), eids.end());
                if (eids.empty())
                    mobs_by_chunk_.erase(bucket);
            }
            // The roster shrank: the chunk's entity list must lose the
            // body too, or the next load would resurrect it. Transient
            // plugin bodies never sat on disk, so this is a no-op for
            // them (kept unconditional: the byte-compare write path
            // discards an unchanged roster anyway).
            markMobsDirtyLocked(it->second->cx, it->second->cz);
        }
        mobs_.erase(it);
        // F10: drop the object body with the record (nested: the object
        // mutex never nests under anything else).
        std::lock_guard<std::mutex> lk2(plugin_objs_mtx_);
        auto oit = plugin_objects_.find(id);
        if (oit != plugin_objects_.end()) {
            obj = std::move(oit->second);
            plugin_objects_.erase(oit);
            // F11: Lua handles to this entity expire now.
            plugin::invalidateHandles<entity::Entity>(obj.get());
        }
    }
    // Observers-only despawn notice (F4), dispatched OUTSIDE mobs_mtx_
    // (a listener calling back into the world must not meet the same
    // mutex this function was holding).
    {
        event::entity::EntityDespawnEvent ev(id, despawnType,
                                             despawnCause ? despawnCause : "removed");
        event::EventManager::get().call(ev);
    }

    // The AI brain of a removed record is garbage: drop it now (the
    // event-driven brain GC — the periodic sweep only exists as a
    // drift safety net).
    if (mob_ai_)
        mob_ai_->forget(id);
    // F10: close the object body first (its onDisable contract), then
    // clear the client copy. A human body also leaves the player list so
    // the client skin cache does not pin a ghost entry.
    if (obj)
        obj->close();
    if (npc_body) {
        // The player-list face is the only face that ever joined a
        // player list: its burst ADD leaves a skin-cache row its REMOVE
        // retires (the wire kind owns the decision — every HumanNpc-kind
        // body spawns through that burst, so every one of them retires
        // its row here).
        std::array<uint8_t, 16> uuid{};
        makeHumanBodyUuid(id, uuid);
        auto list = std::make_shared<network::protocol::PlayerListPacket>();
        list->type = network::protocol::PlayerListPacket::TYPE_REMOVE;
        network::protocol::PlayerListPacket::Entry re;
        re.uuid = uuid;
        list->entries.push_back(std::move(re));
        for (auto& p : Server::getInstance().playersSnapshotRef()) {
            if (p && p->spawned() && !p->isPendingRemoval())
                p->sendPacket(list);
        }
    }
    // Same removal scope as the floating texts: every spawned player of
    // the world, viewers or not — the client ignores unknown ids.
    sendRemoveEntity(this, id);
    return true;
}

MobEntity* World::mob(int64_t eid) {
    std::lock_guard<std::mutex> lk(mobs_mtx_);
    auto it = mobs_.find(eid);
    return (it != mobs_.end()) ? it->second.get() : nullptr;
}

// ---- F10 plugin entity object layer -------------------------------------

std::shared_ptr<entity::Entity> World::entityObject(int64_t eid) {
    std::lock_guard<std::mutex> lk(plugin_objs_mtx_);
    auto it = plugin_objects_.find(eid);
    return (it != plugin_objects_.end()) ? it->second : nullptr;
}

std::vector<std::shared_ptr<entity::Entity>> World::entityObjects() {
    std::lock_guard<std::mutex> lk(plugin_objs_mtx_);
    std::vector<std::shared_ptr<entity::Entity>> out;
    out.reserve(plugin_objects_.size());
    for (auto& [eid, obj] : plugin_objects_)
        if (obj)
            out.push_back(obj);
    return out;
}

int64_t World::spawnEntityObject(std::shared_ptr<entity::Entity> obj, int32_t wireType,
                                 registry::EntityWireKind kind, double x, double y, double z,
                                 float yaw, float pitch) {
    if (!obj || y < 0.0 || y > 255.0)
        return -1;
    {
        std::lock_guard<std::mutex> lk(mobs_mtx_);
        if (mobs_.size() >= cfg_.max_mobs)
            return -1;
    }
    // Cancellable spawn — the same gate the vanilla records answer to.
    {
        event::entity::EntitySpawnEvent ev(cfg_.name, wireType, x, y, z, "plugin");
        event::EventManager::get().call(ev);
        if (ev.isCancelled())
            return -1;
    }
    const int32_t cx = (int32_t)std::floor(x) >> 4;
    const int32_t cz = (int32_t)std::floor(z) >> 4;
    chunks_.getChunk(cx, cz);

    const int64_t eid = Server::getInstance().allocateEid();
    auto record = std::make_unique<MobEntity>();
    record->eid = eid;
    record->type = wireType;
    record->x = x;
    record->y = y;
    record->z = z;
    record->yaw = yaw;
    record->head_yaw = yaw;
    record->pitch = pitch;
    record->cx = cx;
    record->cz = cz;
    record->transient = true;
    record->wire_kind = (uint8_t)kind;
    if (auto* living = dynamic_cast<entity::Living*>(obj.get())) {
        const float h = living->maxHealth();
        record->max_health = h > 0.0f ? h : 20.0f;
        record->health = record->max_health;
    }
    obj->setPosition({x, y, z});
    obj->setRotation(yaw, pitch);
    obj->setRuntimeId(eid); // object and record share one identity from now on
    // Human bodies on the player-list face resolve their skin pair at
    // the source: an empty or odd-sized blob is exactly what kills the
    // 0.15.10 client through the player-list ADD entry, so a spawned
    // body always carries a parseable pair and getEntitySkin reads back
    // the RESOLVED skin, never the caller's blanks. (The wire face
    // would resolve it too; resolving here also protects the persisted
    // row, whose custom-pair test would otherwise discard the odd
    // blob's bytes at every save pass.)
    if (kind == registry::EntityWireKind::HumanNpc) {
        if (auto* h = dynamic_cast<entity::Human*>(obj.get())) {
            if (!entity::Human::isWireSafeSkinSize(h->skinData().size()))
                h->setSkin(h->skinId().empty() ? entity::Human::defaultSkinId()
                                               : h->skinId(),
                           entity::Human::defaultSkinData());
            else if (h->skinId().empty())
                h->setSkin(entity::Human::defaultSkinId(), h->skinData());
        }
    }
    {
        std::lock_guard<std::mutex> lk(mobs_mtx_);
        mobs_.emplace(eid, std::move(record));
        mobs_by_chunk_[packChunkPos(cx, cz)].push_back(eid);
        // Transient bodies never persist — except the core NPC: its row
        // joins the chunk's disk roster (see the NPC persistence block),
        // so the first save sweep carries it. Registry-factory bodies
        // stay roster-invisible exactly as before.
        if (kind == registry::EntityWireKind::HumanNpc)
            markMobsDirtyLocked(cx, cz);
    }
    {
        std::lock_guard<std::mutex> lk(plugin_objs_mtx_);
        plugin_objects_.emplace(eid, std::move(obj));
    }

    // The add face goes to the current chunk viewers; later viewers come
    // in through sendMobsInChunk on the chunk stream (knowsMob dedup).
    const MobEntity* snap = mob(eid);
    if (snap) {
        MobEntity copy = *snap;
        std::shared_ptr<entity::Entity> obj2 = entityObject(eid);
        for (const auto& pk : buildEntityAddFace(copy, obj2))
            sendToChunkViewers(this, cx, cz, pk);
        // Player-form bodies skip the settle (see sendMobGroundSettle);
        // every AddEntityPacket body settles like the mob it is.
        sendMobGroundSettle(this, eid, cx, cz, x, y, z, yaw, yaw, pitch,
                            isPlayerFormBody(copy, obj2));
    }
    return eid;
}

bool World::spawnEntityTo(int64_t eid, Player* viewer) {
    if (!viewer || !viewer->spawned())
        return false;
    const MobEntity* snap = mob(eid);
    if (!snap)
        return false;
    MobEntity copy = *snap;
    std::shared_ptr<entity::Entity> obj = entityObject(eid);
    if (!obj && !copy.transient)
        return false; // vanilla records ride sendMobsInChunk, not this path
    sendEntityAddTo(viewer, copy, obj);
    if (!viewer->knowsMob(eid))
        viewer->rememberMob(eid);
    return true;
}

bool World::despawnEntityFrom(int64_t eid, Player* viewer) {
    if (!viewer)
        return false;
    if (!mob(eid))
        return false;
    viewer->forgetMob(eid);
    auto rm = std::make_shared<network::protocol::RemoveEntityPacket>();
    rm->eid = eid;
    viewer->sendPacket(rm);
    return true;
}

bool World::setEntityNameTag(int64_t eid, const std::string& tag) {
    std::shared_ptr<entity::Entity> obj = entityObject(eid);
    const MobEntity* snap = mob(eid);
    if (!obj || !snap)
        return false;
    obj->setNameTag(tag);
    MobEntity copy = *snap;
    // A renamed NPC must not lose the new tag at the next eviction: the
    // row rides the chunk roster, so the rename marks it for rebuild
    // (the byte-compare write keeps an unchanged roster free).
    if (copy.transient &&
        copy.wire_kind == (uint8_t)registry::EntityWireKind::HumanNpc) {
        std::lock_guard<std::mutex> lk(mobs_mtx_);
        markMobsDirtyLocked(copy.cx, copy.cz);
    }
    // One metadata entry resyncs the wire tag for every current viewer
    // (the floating-text sendNametagUpdate shape).
    using Meta = network::protocol::SetEntityDataPacket;
    auto upd = std::make_shared<Meta>();
    upd->eid = eid;
    Meta::Entry tagEntry;
    tagEntry.index = Meta::PROP_NAMETAG;
    tagEntry.type = Meta::TYPE_STRING;
    tagEntry.sval = tag;
    upd->entries.push_back(tagEntry);
    // Nametag visibility rides the LONG flags property on 1.1.x: bits 14/15
    // request the tag and keep it shown; the entity's own flags are
    // preserved so the update never clobbers invisibility or NoAI.
    Meta::Entry flags;
    flags.index = Meta::PROP_FLAGS;
    flags.type = Meta::TYPE_LONG;
    flags.ival = (int64_t)1 << 14 | (int64_t)1 << 15 |
                 (obj->invisible() ? (int64_t)1 << Meta::FLAG_BIT_INVISIBLE : 0) |
                 (obj->noAi() ? (int64_t)1 << Meta::PROP_NO_AI : 0);
    upd->entries.push_back(flags);
    sendToChunkViewers(this, copy.cx, copy.cz, upd);
    return true;
}

bool World::setEntityNoAi(int64_t eid, bool noAi) {
    std::shared_ptr<entity::Entity> obj = entityObject(eid);
    const MobEntity* snap = mob(eid);
    if (!obj || !snap)
        return false;
    obj->setNoAi(noAi);
    MobEntity copy = *snap;
    // Same persistence contract as setEntityNameTag: a flag change on a
    // persisted NPC body reaches its disk row at the next save sweep.
    if (copy.transient &&
        copy.wire_kind == (uint8_t)registry::EntityWireKind::HumanNpc) {
        std::lock_guard<std::mutex> lk(mobs_mtx_);
        markMobsDirtyLocked(copy.cx, copy.cz);
    }
    using Meta = network::protocol::SetEntityDataPacket;
    auto upd = std::make_shared<Meta>();
    upd->eid = eid;
    // NoAI is flag bit 16 on the 1.1.x LONG flags property; the entity's
    // other client-facing bits are preserved.
    Meta::Entry flags;
    flags.index = Meta::PROP_FLAGS;
    flags.type = Meta::TYPE_LONG;
    flags.ival = (noAi ? (int64_t)1 << Meta::PROP_NO_AI : 0) |
                 (obj->invisible() ? (int64_t)1 << Meta::FLAG_BIT_INVISIBLE : 0);
    upd->entries.push_back(flags);
    sendToChunkViewers(this, copy.cx, copy.cz, upd);
    return true;
}

// The hot half of the equipment API: one pass over the body's stacks,
// both equipment packets straight to the current chunk viewers — always
// sent, zeros included, so a swap TO empty (clearing the hand or the
// armor set) reaches the clients too. The spawn face uses the skip-empty
// appendHumanEquipment instead; a refresh that skipped empty groups
// would leave stale gear rendered forever. Human::setHeldItem /
// Human::setArmorAt call this on every change; plugins that fill stacks
// through their own path call it directly.
bool World::refreshEntityEquipment(int64_t eid) {
    std::shared_ptr<entity::Entity> obj = entityObject(eid);
    const MobEntity* snap = mob(eid);
    if (!obj || !snap)
        return false;
    const entity::Human* h = dynamic_cast<const entity::Human*>(obj.get());
    if (!h)
        return false;
    MobEntity copy = *snap;
    // Same persistence contract as setEntityNameTag: an equipment change
    // on a persisted NPC body reaches its disk row at the next save sweep.
    if (copy.transient &&
        copy.wire_kind == (uint8_t)registry::EntityWireKind::HumanNpc) {
        std::lock_guard<std::mutex> lk(mobs_mtx_);
        markMobsDirtyLocked(copy.cx, copy.cz);
    }
    using namespace network::protocol;
    const item::ItemStack held = h->heldItem();
    auto eq = std::make_shared<MobEquipmentPacket>();
    eq->eid = eid;
    eq->itemId = (int16_t)held.id;
    eq->itemCount = held.isEmpty() ? 0 : (uint8_t)held.count;
    eq->itemDamage = (int16_t)held.meta;
    sendToChunkViewers(this, copy.cx, copy.cz, eq);
    const item::ItemStack helm = h->armorAt(0);
    const item::ItemStack chest = h->armorAt(1);
    const item::ItemStack legs = h->armorAt(2);
    const item::ItemStack boots = h->armorAt(3);
    auto armor = std::make_shared<MobArmorEquipmentPacket>();
    armor->eid = eid;
    armor->helmetId = (int16_t)helm.id;
    armor->helmetCount = helm.isEmpty() ? 0 : (uint8_t)helm.count;
    armor->helmetDamage = (int16_t)helm.meta;
    armor->chestplateId = (int16_t)chest.id;
    armor->chestplateCount = chest.isEmpty() ? 0 : (uint8_t)chest.count;
    armor->chestplateDamage = (int16_t)chest.meta;
    armor->leggingsId = (int16_t)legs.id;
    armor->leggingsCount = legs.isEmpty() ? 0 : (uint8_t)legs.count;
    armor->leggingsDamage = (int16_t)legs.meta;
    armor->bootsId = (int16_t)boots.id;
    armor->bootsCount = boots.isEmpty() ? 0 : (uint8_t)boots.count;
    armor->bootsDamage = (int16_t)boots.meta;
    sendToChunkViewers(this, copy.cx, copy.cz, armor);
    return true;
}

void World::despawnEntitiesOfTypes(const std::vector<int32_t>& types) {
    std::vector<int64_t> doomed;
    {
        std::lock_guard<std::mutex> lk(mobs_mtx_);
        for (auto& [eid, rec] : mobs_) {
            if (rec && rec->transient &&
                std::find(types.begin(), types.end(), rec->type) != types.end())
                doomed.push_back(eid);
        }
    }
    for (int64_t eid : doomed)
        removeMob(eid, "plugin-unload");
    if (!doomed.empty())
        utils::MainLogger::get().info("[Registry] despawned " +
                                      std::to_string(doomed.size()) +
                                      " plugin entities in world '" + name() + "'");
}

void World::tickPluginEntities(uint64_t current_tick) {
    // Snapshot under the object lock, tick outside of it: a plugin tick
    // body may call back into any world API (moveMob, spawnMob, ...) and
    // must never meet this mutex re-entrant.
    std::vector<std::shared_ptr<entity::Entity>> snapshot;
    {
        std::lock_guard<std::mutex> lk(plugin_objs_mtx_);
        if (plugin_objects_.empty())
            return;
        snapshot.reserve(plugin_objects_.size());
        for (auto& [eid, obj] : plugin_objects_)
            if (obj)
                snapshot.push_back(obj);
    }
    for (auto& obj : snapshot)
        obj->tick(current_tick);
}

std::vector<MobEntity*> World::chunkMobs(int32_t cx, int32_t cz) {
    // One small snapshot under the lock: the AI pass visits the world
    // chunk by chunk, so a million-record world never materializes a
    // whole-population pointer list per tick.
    std::vector<MobEntity*> out;
    std::lock_guard<std::mutex> lk(mobs_mtx_);
    auto bucket = mobs_by_chunk_.find(packChunkPos(cx, cz));
    if (bucket == mobs_by_chunk_.end())
        return out;
    out.reserve(bucket->second.size());
    for (int64_t eid : bucket->second) {
        auto it = mobs_.find(eid);
        if (it != mobs_.end() && it->second)
            out.push_back(it->second.get());
    }
    return out;
}

bool World::setMobDataBytes(int64_t id, int32_t cx, int32_t cz,
                            std::initializer_list<std::pair<uint8_t, int8_t>>
                                entries) {
    if (entries.size() == 0)
        return true;
    // Only live records receive the entries (a dying body keeps whatever
    // pose it had; the client wipes it with the RemoveEntity).
    {
        std::lock_guard<std::mutex> lk(mobs_mtx_);
        auto it = mobs_.find(id);
        if (it == mobs_.end() || !it->second || it->second->death_tick != 0)
            return false;
    }
    using Meta = network::protocol::SetEntityDataPacket;
    auto pk = std::make_shared<Meta>();
    pk->eid = id;
    pk->entries.reserve(entries.size());
    for (const auto& [index, value] : entries) {
        Meta::Entry entry;
        entry.index = index;
        entry.type = Meta::TYPE_BYTE;
        entry.ival = value;
        pk->entries.push_back(entry);
    }
    sendToChunkViewers(this, cx, cz, pk);
    return true;
}

std::vector<MobEntity*> World::mobs() {
    std::vector<MobEntity*> out;
    std::lock_guard<std::mutex> lk(mobs_mtx_);
    out.reserve(mobs_.size());
    for (auto& [_, m] : mobs_) {
        if (m)
            out.push_back(m.get());
    }
    return out;
}

size_t World::mobCount() {
    std::lock_guard<std::mutex> lk(mobs_mtx_);
    return mobs_.size();
}

World::EntityCounts World::entityCounts() {
    EntityCounts c;
    {
        std::lock_guard<std::mutex> lk(mobs_mtx_);
        c.mobs = mobs_.size();
    }
    {
        std::lock_guard<std::mutex> lk(dropped_items_mtx_);
        c.droppedItems = dropped_items_.size();
    }
    {
        std::lock_guard<std::mutex> lk(arrows_mtx_);
        c.projectiles = arrows_.size();
    }
    {
        std::lock_guard<std::mutex> lk(splash_potions_mtx_);
        c.projectiles += splash_potions_.size();
    }
    {
        std::lock_guard<std::mutex> lk(xp_bottles_mtx_);
        c.projectiles += xp_bottles_.size();
    }
    {
        std::lock_guard<std::mutex> lk(xp_orbs_mtx_);
        c.xpOrbs = xp_orbs_.size();
    }
    {
        std::lock_guard<std::mutex> lk(falling_blocks_mtx_);
        c.physics = falling_blocks_.size();
    }
    {
        std::lock_guard<std::mutex> lk(primed_tnts_mtx_);
        c.physics += primed_tnts_.size();
    }
    {
        std::lock_guard<std::mutex> lk(floating_texts_mtx_);
        c.floatingTexts = floating_texts_.size();
    }
    {
        std::lock_guard<std::mutex> lk(plugin_objs_mtx_);
        c.pluginEntities = plugin_objects_.size();
    }
    return c;
}

size_t World::tileCount() {
    std::lock_guard<std::mutex> lk(tiles_mtx_);
    return tiles_.size();
}

// ============================================================================
// Mob persistence — mobs are chunk state, exactly like blocks and tile
// entities. The world's mobs_ map is the runtime authority for RESIDENT
// chunks; the region files are the storage authority. Four seams connect
// the two:
//
//   reconcileMobsForChunk — a chunk entering the level spawns records
//       from its entity list, so a restart rejoins the world chunk by
//       chunk with the bodies exactly where they were left;
//   markMobsDirtyLocked   — every mutation (spawn, move, damage, heal,
//       death) flags the owning chunk under mobs_mtx_;
//   syncMobsToChunks      — every save point rebuilds the flagged
//       chunks' entity lists right before the dirty-chunk flush, so mob
//       state rides the same region write as the blocks it stands on;
//   evictMobsForChunk     — an evicted chunk absorbs its alive records
//       into its list and the records are dropped, keeping mob memory
//       bounded by what players can actually see.
//
// Dying bodies (death window open) are never persisted: their despawn is
// scheduled and a restart must not resurrect them mid-animation.
// ============================================================================

void World::rebuildMobBlobs(int32_t cx, int32_t cz, mcp_chunk_t* chunk) {
    // One pass under the mob lock: the alive vanilla records of this
    // chunk leave as vanilla rows, dying bodies stay out (see the
    // section comment), and human-body plugin records leave their full
    // row (geometry included) with the object half pending below.
    std::vector<PersistedMob> rows;
    std::vector<std::pair<int64_t, size_t>> body_slots; // eid -> row slot
    {
        std::lock_guard<std::mutex> lk(mobs_mtx_);
        auto bucket = mobs_by_chunk_.find(packChunkPos(cx, cz));
        if (bucket != mobs_by_chunk_.end()) {
            rows.reserve(bucket->second.size());
            body_slots.reserve(bucket->second.size());
            for (int64_t eid : bucket->second) {
                auto it = mobs_.find(eid);
                if (it == mobs_.end() || !it->second)
                    continue;
                const MobEntity& m = *it->second;
                if (m.death_tick != 0)
                    continue; // Dying bodies never persist.
                if (m.transient) {
                    // Plugin bodies stay off disk - except human bodies
                    // (the HumanNpc wire kind), whose whole state rides
                    // this row (see the generic persistence comment): a
                    // human body is chunk state exactly like a sheep.
                    if (m.wire_kind ==
                        (uint8_t)registry::EntityWireKind::HumanNpc) {
                        PersistedMob r;
                        recordToRow(m, &r);
                        rows.push_back(std::move(r));
                        body_slots.emplace_back(eid, rows.size() - 1);
                    }
                    continue;
                }
                PersistedMob r;
                recordToRow(m, &r);
                rows.push_back(std::move(r));
            }
        }
    }
    // Phase 2 under the object lock alone (the mob data is already
    // copied): fill exactly the slots the human-body records reserved,
    // and drop the slots of headless records - a body without an object
    // has no nametag/skin half to persist, exactly as before. Usually
    // zero, so chunks without human bodies never touch this mutex.
    if (!body_slots.empty()) {
        std::lock_guard<std::mutex> lk(plugin_objs_mtx_);
        std::vector<size_t> dead_slots;
        for (const auto& [eid, slot] : body_slots) {
            auto it = plugin_objects_.find(eid);
            if (it == plugin_objects_.end() || !it->second) {
                dead_slots.push_back(slot);
                continue;
            }
            if (auto* h = dynamic_cast<entity::Human*>(it->second.get()))
                fillHumanBodyFields(*h, &rows[slot]);
            else
                dead_slots.push_back(slot);
        }
        if (!dead_slots.empty()) {
            std::sort(dead_slots.begin(), dead_slots.end(),
                      std::greater<size_t>());
            for (size_t slot : dead_slots)
                rows.erase(rows.begin() + (std::ptrdiff_t)slot);
        }
    }
    // The chunk write runs outside both locks; writeChunkEntities reports
    // whether the bytes actually changed, so an untouched roster never
    // costs a chunk rewrite.
    if (MobChunkCodec::writeChunkEntities(chunk, rows))
        chunk->dirty = true;
}

void World::syncMobsToChunks() {
    std::vector<uint64_t> dirty;
    {
        std::lock_guard<std::mutex> lk(mobs_mtx_);
        if (mobs_dirty_chunks_.empty())
            return; // The common case: no mob changed since the last save.
        dirty.assign(mobs_dirty_chunks_.begin(), mobs_dirty_chunks_.end());
        mobs_dirty_chunks_.clear();
    }
    for (uint64_t key : dirty) {
        const int32_t cx = (int32_t)(key >> 32);
        const int32_t cz = (int32_t)(key & 0xFFFFFFFFULL);
        mcp_chunk_t* c = chunks_.getChunkIfLoaded(cx, cz);
        // Records exist only for resident chunks (spawnMob and moveMob
        // force the owning chunk), so a miss here cannot strand a body.
        if (c)
            rebuildMobBlobs(cx, cz, c);
    }
}

void World::evictMobsForChunk(int32_t cx, int32_t cz) {
    const uint64_t key = packChunkPos(cx, cz);
    {
        std::lock_guard<std::mutex> lk(mobs_mtx_);
        mobs_dirty_chunks_.erase(key); // The roster leaves memory below.
    }

    // Snapshot the alive bodies and drop every record of this chunk -
    // they live and die with it. A record dropped mid-death-animation
    // surrenders its despawn slot; the goodbye packets below close the
    // client-side animation.
    std::vector<PersistedMob> rows;
    std::vector<int64_t> gone;
    std::vector<std::pair<int64_t, int32_t>> despawned;
    std::vector<std::shared_ptr<entity::Entity>> evicted_objects; // F10 plugin bodies
    {
        std::lock_guard<std::mutex> lk(mobs_mtx_);
        auto bucket = mobs_by_chunk_.find(key);
        if (bucket == mobs_by_chunk_.end())
            return;
        rows.reserve(bucket->second.size());
        gone.reserve(bucket->second.size());
        for (int64_t eid : bucket->second) {
            auto it = mobs_.find(eid);
            if (it == mobs_.end() || !it->second)
                continue;
            despawned.emplace_back(eid, it->second->type);
            if (it->second->transient) {
                // F10: plugin bodies never persist - the object layer
                // owns their whole life, and eviction ends it. Human
                // bodies are the exception: their row joins the roster
                // like a vanilla mob's, so the body comes back when the
                // chunk (or the whole world) does.
                const bool human_body =
                    it->second->wire_kind ==
                    (uint8_t)registry::EntityWireKind::HumanNpc;
                PersistedMob r;
                if (human_body && it->second->death_tick == 0)
                    recordToRow(*it->second, &r);
                {
                    std::lock_guard<std::mutex> lk2(plugin_objs_mtx_);
                    auto oit = plugin_objects_.find(eid);
                    if (human_body && r.health > 0.0f &&
                        oit != plugin_objects_.end() && oit->second) {
                        if (auto* h =
                                dynamic_cast<entity::Human*>(oit->second.get()))
                            fillHumanBodyFields(*h, &r);
                        else
                            r = PersistedMob{}; // No skin half to persist.
                    }
                    if (oit != plugin_objects_.end()) {
                        evicted_objects.push_back(std::move(oit->second));
                        plugin_objects_.erase(oit);
                        // F11: Lua handles to this entity expire now.
                        plugin::invalidateHandles<entity::Entity>(
                            evicted_objects.back().get());
                    }
                }
                if (r.row_kind != 0)
                    rows.push_back(std::move(r));
            } else if (it->second->death_tick == 0) {
                PersistedMob r;
                recordToRow(*it->second, &r);
                rows.push_back(std::move(r));
            } else if (dying_mobs_ > 0) {
                --dying_mobs_;
            }
            gone.push_back(eid);
            mobs_.erase(it);
        }
        mobs_by_chunk_.erase(bucket);
    }

    // Observers-only despawn notices (F4), dispatched OUTSIDE mobs_mtx_:
    // a listener that calls back into the world must not meet the same
    // mutex this function was holding.
    for (const auto& [eid, type] : despawned) {
        event::entity::EntityDespawnEvent dev(eid, type, "chunk");
        event::EventManager::get().call(dev);
    }
    // F10: evicted plugin bodies close like any despawn.
    for (auto& o : evicted_objects)
        if (o)
            o->close();

    // The chunk's brains are garbage with its records (the reload
    // allocates fresh eids): drop them event-driven, like removeMob.
    if (mob_ai_) {
        for (int64_t eid : gone)
            mob_ai_->forget(eid);
    }

    // The chunk is still resident (caller contract: this runs before
    // ChunkManager::unloadChunk, mirroring evictTilesForChunk), so the
    // bodies land in the list the eviction is about to write.
    mcp_chunk_t* c = chunks_.getChunkIfLoaded(cx, cz);
    if (c && MobChunkCodec::writeChunkEntities(c, rows))
        c->dirty = true;

    // The reload allocates fresh eids, so every viewer who still knows
    // the old ones needs one goodbye packet or the client keeps the body
    // rendered as a ghost beside its re-spawned twin.
    for (int64_t eid : gone) {
        auto rm = std::make_shared<network::protocol::RemoveEntityPacket>();
        rm->eid = eid;
        for (auto& p : Server::getInstance().playersSnapshotRef()) {
            if (!p || !p->spawned() || p->isPendingRemoval() || p->getWorld() != this)
                continue;
            if (p->knowsMob(eid)) {
                p->forgetMob(eid);
                p->sendPacket(rm);
            }
        }
    }
}

void World::reconcileMobsForChunk(int32_t cx, int32_t cz) {
    mcp_chunk_t* c = chunks_.getChunkIfLoaded(cx, cz);
    if (!c)
        return;

    // A roster already in memory for this chunk is newer than the disk
    // list: the only way one exists is a mob that moved into this chunk
    // while it was not resident, and its state must win over the stale
    // rows on disk.
    bool residentWins = false;
    {
        std::lock_guard<std::mutex> lk(mobs_mtx_);
        residentWins = mobs_by_chunk_.find(packChunkPos(cx, cz)) !=
                       mobs_by_chunk_.end();
    }
    if (residentWins) {
        rebuildMobBlobs(cx, cz, c);
        return;
    }

    const std::vector<PersistedMob> rows = MobChunkCodec::readChunkEntities(c);
    if (rows.empty())
        return;

    {
        std::lock_guard<std::mutex> lk(mobs_mtx_);
        for (const PersistedMob& p : rows) {
            if (mobs_.size() >= cfg_.max_mobs)
                break; // The cap is the spawn-time cap; restore respects it too.

            // Eids come fresh from the Server counter: a restored world
            // never collides with the login-time player id space, and
            // clients that still know the previous session's ids get a
            // clean re-add through sendMobsInChunk.
            const int64_t eid = Server::getInstance().allocateEid();

            if (p.row_kind == kPersistedRowVanilla) {
                if (!entity::isValidMobType(p.type))
                    continue; // Registry shrank or the list was hand-edited.

                // The saved ceiling wins (a plugin-raised max health
                // survives), with the registry as the fallback for garbage
                // rows; health is clamped back under it and a zero-health
                // row is a corpse the list should not have kept.
                float maxHp = p.max_health;
                if (!(maxHp > 0.0f) || maxHp > entity::mobMaxHealth(p.type) * 64.0f)
                    maxHp = entity::mobMaxHealth(p.type);
                float hp = p.health;
                if (!(hp > 0.0f))
                    continue;
                if (hp > maxHp)
                    hp = maxHp;

                auto record = std::make_unique<MobEntity>();
                record->eid = eid;
                record->type = p.type;
                record->x = p.x;
                record->y = p.y;
                record->z = p.z;
                record->yaw = p.yaw;
                record->pitch = p.pitch;
                record->cx = cx;
                record->cz = cz;
                record->max_health = maxHp;
                record->health = hp;
                mobs_.emplace(eid, std::move(record));
                mobs_by_chunk_[packChunkPos(cx, cz)].push_back(eid);
                continue;
            }

            // Object rows (human bodies, plus the legacy entity-face rows
            // the codec maps onto the generic kinds): one record AND one
            // object body per row. The registry factory comes first - a
            // row whose type is a factory-bearing plugin type rebuilds the
            // plugin's real subclass - and every other row rebuilds a
            // plain entity::Human carrying the persisted state. Runs under
            // the same lock pair the eviction established (mobs ->
            // plugin_objs), inside the same residency window, so a chunk
            // can never restore twice without its records leaving memory
            // in between - reloads are evict-then-restore, never
            // double-restore.
            float maxHp = p.max_health;
            const float regMax =
                p.type > 0 ? entity::mobMaxHealth(p.type) : 0.0f;
            if (!(maxHp > 0.0f) || (regMax > 0.0f && maxHp > regMax * 64.0f))
                maxHp = regMax > 0.0f ? regMax : 20.0f;
            float hp = p.health;
            if (!(hp > 0.0f))
                continue; // A corpse row the list should not have kept.
            if (hp > maxHp)
                hp = maxHp;

            std::shared_ptr<entity::Entity> obj;
            registry::EntityWireKind kind = registry::EntityWireKind::Mob;
            int32_t type = p.type;
            const registry::EntityTypeInfo* reg =
                type > 0 ? registry::PluginRegistries::get().findEntityType(type)
                         : nullptr;
            if (reg && reg->factory) {
                obj = reg->factory(this);
                kind = reg->kind;
            }
            if (!obj) {
                // The registry lost the type (the owning plugin is not
                // loaded) or the row never carried one: restore the
                // generic body the data describes.
                obj = std::make_shared<entity::Human>(0, nullptr);
                kind = p.row_kind == kPersistedRowHumanBody
                           ? registry::EntityWireKind::HumanNpc
                           : registry::EntityWireKind::Mob;
                // A mob-kind row whose face id this build cannot render
                // would draw an invisible AddEntityPacket: the player-list
                // face keeps the body visible (nametag + the default skin)
                // until the owning plugin returns.
                if (kind == registry::EntityWireKind::Mob &&
                    !entity::isValidMobType(type)) {
                    kind = registry::EntityWireKind::HumanNpc;
                    type = 0;
                }
            }
            obj->setPosition({p.x, p.y, p.z});
            obj->setRotation(p.yaw, p.pitch);
            obj->setNoAi(p.no_ai);
            if (auto* h = dynamic_cast<entity::Human*>(obj.get())) {
                h->setNameTag(p.name_tag.empty() ? "NPC" : p.name_tag);
                // The same source resolution the wire face runs: an absent
                // pair (the default never rides disk) re-resolves into the
                // deterministic default, a custom pair keeps its bytes, and
                // an odd-sized blob swaps for the default.
                h->setSkin(p.skin_id.empty() ? entity::Human::defaultSkinId()
                                             : p.skin_id,
                           entity::Human::isWireSafeSkinSize(p.skin_data.size())
                               ? p.skin_data
                               : entity::Human::defaultSkinData());
            }
            obj->setRuntimeId(eid); // object and record share one identity

            auto record = std::make_unique<MobEntity>();
            record->eid = eid;
            record->type = type;
            record->x = p.x;
            record->y = p.y;
            record->z = p.z;
            record->yaw = p.yaw;
            record->head_yaw = p.head_yaw;
            record->pitch = p.pitch;
            record->cx = cx;
            record->cz = cz;
            record->max_health = maxHp;
            record->health = hp;
            record->transient = true;
            record->wire_kind = (uint8_t)kind;
            mobs_.emplace(eid, std::move(record));
            mobs_by_chunk_[packChunkPos(cx, cz)].push_back(eid);
            {
                std::lock_guard<std::mutex> lk2(plugin_objs_mtx_);
                plugin_objects_.emplace(eid, std::move(obj));
            }
        }
    }
    // The blobs already mirror these rows (that is where they came
    // from): no dirty marking, no packets. sendMobsInChunk re-adds every
    // restored entity - vanilla records and object bodies alike - to the
    // viewers that stream this chunk from now on.
}

void World::migrateLegacyMobs() {
    const std::vector<PersistedMob> legacy =
        MobChunkCodec::loadLegacyMobsDat(legacy_mobs_path_);
    if (legacy.empty())
        return; // No legacy file (or an empty one): the region files rule.

    // Group the rows by owning chunk; the ordered map keeps the flush
    // deterministic.
    std::map<uint64_t, std::vector<PersistedMob>> byChunk;
    for (const PersistedMob& m : legacy) {
        const int32_t cx = (int32_t)std::floor(m.x) >> 4;
        const int32_t cz = (int32_t)std::floor(m.z) >> 4;
        byChunk[packChunkPos(cx, cz)].push_back(m);
    }

    size_t migrated = 0;
    for (const auto& [key, rows] : byChunk) {
        const int32_t cx = (int32_t)(key >> 32);
        const int32_t cz = (int32_t)(key & 0xFFFFFFFFULL);
        // Force the chunk resident (disk load or generation, the same
        // machinery a player stream uses): the rows must land in the
        // chunk that will actually be written, not in a detached copy.
        mcp_chunk_t* c = chunks_.getChunk(cx, cz);
        if (!c)
            continue;
        if (MobChunkCodec::writeChunkEntities(c, rows))
            c->dirty = true;
        // The install reconcile ran before the rows existed, so the
        // records are built here from the blobs just written.
        reconcileMobsForChunk(cx, cz);
        migrated += rows.size();
    }
    // Durable before the legacy file retires: a crash right after the
    // migration must find the bodies in the region files, not nowhere.
    chunks_.flushDirty();
    if (provider_)
        provider_->flushPendingSaves();
    if (std::remove(legacy_mobs_path_.c_str()) == 0) {
        utils::MainLogger::get().info(
            "World '" + cfg_.name + "': migrated " + std::to_string(migrated) +
            " mob(s) from the legacy mobs.dat into the region files");
    }
}

// ============================================================================
// Mob combat — the vanilla-shaped damage pipeline for world mob records.
// Mobs are not entity::Living objects, so this is the world-side mirror of
// the Living::damage funnel: cancellable events, health application, the
// hurt flash, era knockback and a full death sequence. Three locked phases
// keep every re-entrant surface (plugin listeners may call back into world
// APIs) free of mobs_mtx_ while it runs.
// ============================================================================

namespace {

// Era drop table: one row per (mob type, item). Counts roll in
// [minCount, maxCount] per death, matching the vanilla ranges; mobs
// missing from the table drop nothing (the water and ambient families).
struct MobDropRow {
    int32_t type;
    uint16_t item;
    uint16_t meta;
    uint8_t minCount;
    uint8_t maxCount;
};

constexpr MobDropRow kMobDrops[] = {
    {entity::EntityTypeId::CHICKEN, item::ITEM_FEATHER, 0, 0, 2},
    {entity::EntityTypeId::CHICKEN, item::ITEM_RAW_CHICKEN, 0, 1, 1},
    {entity::EntityTypeId::COW, item::ITEM_LEATHER, 0, 0, 2},
    {entity::EntityTypeId::COW, item::ITEM_RAW_BEEF, 0, 1, 3},
    {entity::EntityTypeId::MOOSHROOM, item::ITEM_RAW_BEEF, 0, 1, 3},
    {entity::EntityTypeId::PIG, item::ITEM_RAW_PORKCHOP, 0, 1, 3},
    {entity::EntityTypeId::SHEEP, item::WOOL, 0, 1, 1},
    {entity::EntityTypeId::ZOMBIE, item::ITEM_ROTTEN_FLESH, 0, 0, 2},
    {entity::EntityTypeId::ZOMBIE_PIGMAN, item::ITEM_ROTTEN_FLESH, 0, 0, 1},
    {entity::EntityTypeId::ZOMBIE_VILLAGER, item::ITEM_ROTTEN_FLESH, 0, 0, 2},
    {entity::EntityTypeId::HUSK, item::ITEM_ROTTEN_FLESH, 0, 0, 2},
    {entity::EntityTypeId::SKELETON, item::ITEM_ARROW, 0, 0, 2},
    {entity::EntityTypeId::SKELETON, item::ITEM_BONE, 0, 0, 2},
    {entity::EntityTypeId::STRAY, item::ITEM_ARROW, 0, 0, 2},
    {entity::EntityTypeId::STRAY, item::ITEM_BONE, 0, 0, 2},
    {entity::EntityTypeId::WITHER_SKELETON, item::ITEM_BONE, 0, 0, 2},
    {entity::EntityTypeId::SPIDER, item::ITEM_STRING, 0, 0, 2},
    {entity::EntityTypeId::CREEPER, item::ITEM_GUNPOWDER, 0, 0, 2},
};

// Reference attackTime damage-immunity window: 10 ticks (0.5 s at 20 TPS),
// the same window Living::attack enforces for body victims.
constexpr uint64_t kAttackTimeTicks = 10;

// Ticks a killed mob's body stays for the death animation before
// tickMobDeaths removes the record (the vanilla death time).
constexpr uint64_t kMobDeathWindow = 20;

// The AI actuation consumes knockback only while it is fresh: a shove
// left unconsumed for the whole window (the mob's chunk stayed gated)
// expires instead of firing long after the hit.
constexpr uint64_t kKnockbackFreshTicks = 5;

// One EntityEventPacket (hurt flash / death animation) to the viewers of
// the mob's chunk — the mob-scoped shape of Living::broadcastHurtFlash.
void sendMobEntityEvent(World* w, int64_t eid, int32_t cx, int32_t cz, uint8_t event) {
    auto ev = std::make_shared<network::protocol::EntityEventPacket>();
    ev->eid = eid;
    ev->event = event;
    sendToChunkViewers(w, cx, cz, ev);
}

// The death sequence every lethal path shares: death notification, vanilla
// drops, and the death animation. Runs with no lock held.
void runMobDeathEffects(World* w, int64_t eid, int32_t type,
                        event::entity::DamageCause cause, entity::Entity* damager,
                        double x, double y, double z, int32_t cx, int32_t cz) {
    // Pure notification — deaths are not cancellable (cancel the damage
    // event carrying the lethal hit instead).
    event::EventManager::get().fire<event::entity::EntityDeathEvent>(eid, type, cause, damager);

    // A dying creeper keeps its last swell data on the client for the
    // whole death window (setMobDataBytes skips dying bodies). The client
    // steps its own swell progress by the direction byte, so the reset
    // carries the vanilla defuse direction (-1) — a 0 would freeze the
    // client's swell at whatever the fuse reached, and the stuck swell
    // blend is what drowned the death animation.
    if (type == entity::EntityTypeId::CREEPER) {
        using Meta = network::protocol::SetEntityDataPacket;
        auto reset = std::make_shared<Meta>();
        reset->eid = eid;
        Meta::Entry entry;
        entry.index = Meta::PROP_SWELL_DIR;
        entry.type = Meta::TYPE_BYTE;
        entry.ival = -1;
        reset->entries.push_back(entry);
        sendToChunkViewers(w, cx, cz, reset);
    }

    for (const MobDropRow& d : kMobDrops) {
        if (d.type != type)
            continue;
        const int span = (int)d.maxCount - (int)d.minCount;
        const int count = (int)d.minCount + (span > 0 ? std::rand() % (span + 1) : 0);
        if (count > 0)
            w->dropItemAt(x, y + 0.4, z, d.item, (uint8_t)count, d.meta);
    }

    sendMobEntityEvent(w, eid, cx, cz, network::protocol::EntityEventPacket::DEATH_ANIMATION);
}

} // namespace

entity::DamageApply World::damageMob(int64_t eid, float amount, entity::Entity* damager,
                                     event::entity::DamageCause cause, float knockback) {
    if (amount <= 0.0f)
        return entity::DamageApply::CANCELLED;

    // Phase 1 — validate under the lock. Events must not fire with
    // mobs_mtx_ held: a listener that touches world APIs would re-enter
    // the same mutex. The reference damage-immunity window state is read
    // here too; the cancellation itself happens in phase 2 once the
    // projected final damage is known.
    int32_t type = 0;
    bool in_window = false;
    float window_last_damage = 0.0f;
    {
        std::lock_guard<std::mutex> lk(mobs_mtx_);
        auto it = mobs_.find(eid);
        if (it == mobs_.end() || !it->second)
            return entity::DamageApply::CANCELLED;
        const MobEntity& m = *it->second;
        if (m.death_tick != 0 || m.health <= 0.0f)
            return entity::DamageApply::CANCELLED; // Dying bodies take no more damage.
        type = m.type;
        // A record never hit carries last_damage 0, so the in-window
        // comparison below can never cancel a positive-damage hit on it.
        if (damager) {
            const uint64_t now_tick = Server::getInstance().getCurrentTick();
            if (now_tick - m.last_hurt_tick < kAttackTimeTicks) {
                in_window = true;
                window_last_damage = m.last_damage;
            }
        }
    }

    // Phase 2 — the cancellable damage event with the reference modifier
    // rates. Mob victims have no C++ Entity object: listeners identify
    // them through (victimEid, victimType).
    float kb_base = knockback;
    float accepted_base = amount;
    if (damager) {
        event::entity::EntityDamageByEntityEvent ev(nullptr, amount, damager, cause, eid, type);
        ev.applyReferenceModifiers();
        ev.addAttackerModifiers();
        ev.setKnockBack(kb_base);
        // The reference immunity: inside the 10-tick window a hit lands
        // only when its projected final damage exceeds the last accepted
        // hit's base damage, so a stronger hit still breaks through.
        if (in_window && window_last_damage >= ev.getFinalDamage())
            ev.setCancelled();
        event::EventManager::get().call(ev);
        if (ev.isCancelled())
            return entity::DamageApply::CANCELLED;
        accepted_base = ev.getDamage(event::entity::MODIFIER_BASE);
        amount = std::round(ev.getFinalDamage());
        kb_base = ev.getKnockBack();
    } else {
        event::entity::EntityDamageEvent ev(nullptr, amount, cause, eid, type);
        ev.applyReferenceModifiers();
        event::EventManager::get().call(ev);
        if (ev.isCancelled())
            return entity::DamageApply::CANCELLED;
        amount = std::round(ev.getFinalDamage());
    }
    if (amount <= 0.0f)
        return entity::DamageApply::CANCELLED;

    // Phase 3 — apply under the lock and re-validate: phase 2 ran plugin
    // code, and a competing hit may have landed in between.
    bool killed = false;
    double mx = 0.0, my = 0.0, mz = 0.0;
    float kbx = 0.0f, kbz = 0.0f;
    int32_t cx = 0, cz = 0;
    float post_health = 0.0f;
    bool had_object = false;
    {
        std::lock_guard<std::mutex> lk(mobs_mtx_);
        auto it = mobs_.find(eid);
        if (it == mobs_.end() || !it->second)
            return entity::DamageApply::CANCELLED;
        MobEntity& m = *it->second;
        if (m.death_tick != 0 || m.health <= 0.0f)
            return entity::DamageApply::CANCELLED;
        m.health -= amount;
        if (m.health < 0.0f)
            m.health = 0.0f;
        killed = m.health <= 0.0f;
        post_health = m.health;
        had_object = m.transient;
        mx = m.x;
        my = m.y;
        mz = m.z;
        cx = m.cx;
        cz = m.cz;
        markMobsDirtyLocked(cx, cz); // Persisted state changed (see damageMob).
        if (killed) {
            m.death_tick = Server::getInstance().getCurrentTick() + kMobDeathWindow;
            ++dying_mobs_;
        } else if (damager) {
            // Era knockback with the event's knockback base: same impulse
            // shape the player-vs-player melee applies. The clients get
            // the full 3D shove; the server record follows through the AI
            // carry-over consumed by the next actuation pass.
            const double dx = mx - damager->position().x;
            const double dz = mz - damager->position().z;
            double f = std::sqrt(dx * dx + dz * dz);
            if (f > 1e-6) {
                f = 1.0 / f;
                kbx = (float)(dx * f * kb_base);
                kbz = (float)(dz * f * kb_base);
                m.kbx = kbx;
                m.kbz = kbz;
                m.kb_tick = Server::getInstance().getCurrentTick();
            }
            // The panic reflex rides every hit, with or without a
            // knockback vector: the away-from-threat direction and the
            // tick it landed, consumed by the AI's next pass. Passive
            // mobs bolt immediately; the FLAGS sprint bit carries the
            // pose. Hostile/neutral records stamp the same fields —
            // their brains simply have no panic goal, so their combat
            // behaviors stay untouched.
            if (f > 1e-6) {
                m.panic_dir_x = (float)(dx * f);
                m.panic_dir_z = (float)(dz * f);
            } else {
                // Degenerate same-cell hit: flee along the mob's own
                // facing rather than stamping a zero direction.
                m.panic_dir_x = -std::sin((double)m.yaw * 3.14159265358979323846 / 180.0);
                m.panic_dir_z = std::cos((double)m.yaw * 3.14159265358979323846 / 180.0);
            }
            m.panic_tick = Server::getInstance().getCurrentTick();
            // Last-attacker stamp plus the reference damage-immunity
            // window bookkeeping: the 0.8.1-era target goals read the
            // attacker fields, the next in-window hit comparison reads
            // the accepted base damage.
            m.last_hurt_by_eid = damager->runtimeId();
            m.last_hurt_by_player = dynamic_cast<Player*>(damager) != nullptr;
            m.last_hurt_tick = m.panic_tick;
            m.last_damage = accepted_base;
        }
    }

    // F10: mirror the applied damage onto the plugin object body (the
    // record stays the wire/persistence authority; the object is the
    // plugin's view). One dynamic_cast, no event — the event already
    // fired once above.
    if (had_object) {
        std::lock_guard<std::mutex> lk(plugin_objs_mtx_);
        auto it = plugin_objects_.find(eid);
        if (it != plugin_objects_.end() && it->second) {
            if (auto* living = dynamic_cast<entity::Living*>(it->second.get()))
                living->setHealth(post_health);
        }
    }
    if (killed) {
        runMobDeathEffects(this, eid, type, cause, damager, mx, my, mz, cx, cz);
        return entity::DamageApply::KILLED;
    }

    // Survived: the red flash is the only wire feedback a mob needs (its
    // health bar is not client-rendered). Both feedback packets ride the
    // unordered stream and flush RIGHT NOW instead of waiting for the
    // end-of-tick batch flush: the strike and the red flash then land in
    // one round trip even on heavy ticks, with no extra packets.
    sendMobEntityEvent(this, eid, cx, cz, network::protocol::EntityEventPacket::HURT_ANIMATION);
    if (kbx != 0.0f || kbz != 0.0f) {
        auto motion = std::make_shared<network::protocol::SetEntityMotionPacket>();
        motion->entities.push_back({eid, kbx, kb_base, kbz});
        sendToChunkViewers(this, cx, cz, motion);
    }
    for (auto& p : Server::getInstance().playersSnapshotRef()) {
        if (p && p->spawned() && !p->isPendingRemoval() && p->getWorld() == this &&
            p->canSeeBlock(cx, cz))
            p->flushUnorderedNow();
    }
    return entity::DamageApply::HURT;
}

void World::mobEntityEvent(int64_t eid, int32_t cx, int32_t cz, uint8_t event) {
    sendMobEntityEvent(this, eid, cx, cz, event);
}

bool World::setMobHealth(int64_t eid, float hp) {
    // Phase 1 — validate (no events, no writes inside the lock).
    bool lower = false;
    int32_t type = 0;
    {
        std::lock_guard<std::mutex> lk(mobs_mtx_);
        auto it = mobs_.find(eid);
        if (it == mobs_.end() || !it->second)
            return false;
        const MobEntity& m = *it->second;
        if (m.death_tick != 0 || m.health <= 0.0f)
            return false; // Dying bodies are immutable.
        lower = hp < m.health;
        type = m.type;
    }

    // Phase 2 — clamp + apply, re-validated like damageMob.
    bool died = false;
    double mx = 0.0, my = 0.0, mz = 0.0;
    int32_t cx = 0, cz = 0;
    {
        std::lock_guard<std::mutex> lk(mobs_mtx_);
        auto it = mobs_.find(eid);
        if (it == mobs_.end() || !it->second)
            return false;
        MobEntity& m = *it->second;
        if (m.death_tick != 0 || m.health <= 0.0f)
            return false;
        if (hp < 0.0f)
            hp = 0.0f;
        if (hp > m.max_health)
            hp = m.max_health;
        m.health = hp;
        died = m.health <= 0.0f;
        mx = m.x;
        my = m.y;
        mz = m.z;
        cx = m.cx;
        cz = m.cz;
        markMobsDirtyLocked(cx, cz); // Persisted state changed (see damageMob).
        if (died) {
            m.death_tick = Server::getInstance().getCurrentTick() + kMobDeathWindow;
            ++dying_mobs_;
        }
    }

    if (died) {
        runMobDeathEffects(this, eid, type, event::entity::DamageCause::CUSTOM, nullptr, mx, my,
                           mz, cx, cz);
        return true;
    }
    // A lowered body flashes like a hurt; raises are silent heals.
    if (lower)
        sendMobEntityEvent(this, eid, cx, cz,
                           network::protocol::EntityEventPacket::HURT_ANIMATION);
    return true;
}

bool World::setMobMaxHealth(int64_t eid, float max) {
    if (max <= 0.0f)
        return false;
    std::lock_guard<std::mutex> lk(mobs_mtx_);
    auto it = mobs_.find(eid);
    if (it == mobs_.end() || !it->second)
        return false;
    MobEntity& m = *it->second;
    if (m.death_tick != 0)
        return false;
    m.max_health = max;
    if (m.health > max)
        m.health = max; // The ceiling pulls the current value down with it.
    markMobsDirtyLocked(m.cx, m.cz); // A plugin-raised ceiling must survive restarts.
    return true;
}

void World::tickMobDeaths(uint64_t current_tick) {
    std::vector<int64_t> due;
    {
        std::lock_guard<std::mutex> lk(mobs_mtx_);
        if (dying_mobs_ == 0)
            return; // The common case: nothing is dying.
        due.reserve(dying_mobs_);
        for (auto& [eid, m] : mobs_) {
            if (m && m->death_tick != 0 && current_tick >= m->death_tick)
                due.push_back(eid);
        }
    }
    // removeMob re-locks and drops dying_mobs_ per record; the
    // RemoveEntityPacket closes the client-side death animation.
    for (int64_t eid : due)
        removeMob(eid, "death");
}

void World::sendMobsInChunk(int32_t cx, int32_t cz, Player* viewer) {
    if (!viewer || !viewer->spawned())
        return;
    // Snapshot under the lock, send outside of it: sendPacket never runs
    // with mobs_mtx_ held (no lock-order coupling with the player's own
    // streaming locks).
    std::vector<MobEntity> pending;
    {
        std::lock_guard<std::mutex> lk(mobs_mtx_);
        auto bucket = mobs_by_chunk_.find(packChunkPos(cx, cz));
        if (bucket == mobs_by_chunk_.end())
            return;
        pending.reserve(bucket->second.size());
        for (int64_t eid : bucket->second) {
            auto it = mobs_.find(eid);
            if (it == mobs_.end() || !it->second)
                continue;
            if (!viewer->knowsMob(eid))
                pending.push_back(*it->second);
        }
    }
    for (const MobEntity& m : pending) {
        viewer->rememberMob(m.eid);
        // F10: plugin bodies add through their registered wire face
        // (player-list + AddPlayerPacket for NPCs, the item packet for
        // drops); vanilla records keep the plain AddEntityPacket.
        if (m.transient) {
            std::shared_ptr<entity::Entity> obj = entityObject(m.eid);
            sendEntityAddTo(viewer, m, obj);
        } else {
            viewer->sendPacket(
                buildMobAddPacket(m.eid, m.type, m.x, m.y, m.z, m.yaw, m.pitch));
        }
        // A fresh AddEntity resets the client copy — resolve its grounded
        // state again (the chicken wing state, see sendMobGroundSettle).
        // Player-form bodies skip it: their client copy is frozen by the
        // NoAI flag and the landing motion would drag it underground.
        sendMobGroundSettle(this, m.eid, m.cx, m.cz, m.x, m.y, m.z, m.yaw,
                            m.head_yaw, m.pitch,
                            m.wire_kind ==
                                (uint8_t)registry::EntityWireKind::HumanNpc);
        // A mob that already carries effects replays them to the new viewer:
        // the client's MobEffectPacket handler resolves against Level::getEntity
        // and this AddEntity just created the entry, so the ADD packets must
        // follow immediately, with the tint metadata last.
        std::vector<std::shared_ptr<entity::Effect>> effects;
        {
            std::lock_guard<std::mutex> lk(mob_effects_mtx_);
            auto it = mob_effects_.find(m.eid);
            if (it != mob_effects_.end())
                effects = it->second;
        }
        for (const auto& e : effects) {
            sendMobEffectToViewers(m.eid, m.cx, m.cz, *e,
                                   network::protocol::MobEffectPacket::EVENT_ADD);
        }
        if (!effects.empty())
            broadcastMobPotionColor(m.eid, m.cx, m.cz, effects);
    }
}

void World::sendDroppedItemsInChunk(int32_t cx, int32_t cz, Player* viewer) {
    if (!viewer || !viewer->spawned())
        return;
    // Snapshot under the lock, send outside of it (same lock-order
    // discipline as sendMobsInChunk). Dropped items are few and short-lived,
    // so a linear scan beats maintaining a per-chunk bucket that would have
    // to track items crossing chunk borders while they slide.
    std::vector<DroppedItem> pending;
    {
        std::lock_guard<std::mutex> lk(dropped_items_mtx_);
        pending.reserve(dropped_items_.size());
        for (auto& [_, di] : dropped_items_) {
            if (!di || di->taken)
                continue;
            if (((int32_t)std::floor(di->x) >> 4) != cx ||
                ((int32_t)std::floor(di->z) >> 4) != cz)
                continue;
            pending.push_back(*di);
        }
    }

    for (const DroppedItem& di : pending) {
        auto pk = std::make_shared<network::protocol::AddItemEntityPacket>();
        pk->eid = di.eid;
        pk->itemId = (int16_t)di.itemId;
        pk->itemCount = di.count;
        pk->itemDamage = (int16_t)di.damage;
        pk->itemNbt = di.nbt;
        // The current position and motion, not the spawn ones: the client's
        // putEntity replaces a known eid, so this doubles as a resync for
        // viewers that already hold the item.
        pk->x = (float)di.x;
        pk->y = (float)di.y;
        pk->z = (float)di.z;
        pk->speedX = (float)di.vx;
        pk->speedY = (float)di.vy;
        pk->speedZ = (float)di.vz;
        viewer->sendPacket(pk);
    }
}

void World::tickArrows(uint64_t current_tick) {
    std::vector<ArrowEntity*> snapshot;
    {
        std::lock_guard<std::mutex> lk(arrows_mtx_);
        snapshot.reserve(arrows_.size());
        for (auto& [_, a] : arrows_) {
            if (a && !a->taken)
                snapshot.push_back(a.get());
        }
    }
    if (snapshot.empty())
        return;

    // Mob snapshot for the arrow-vs-mob scans; mob-free worlds skip the
    // whole surface with one O(1) count probe.
    std::vector<world::MobEntity*> mob_scan;
    if (mobCount() > 0)
        mob_scan = mobs();

    for (ArrowEntity* a : snapshot) {
        if (current_tick - a->spawn_tick > 1200) {
            a->taken = true;
            auto rm = std::make_shared<network::protocol::RemoveEntityPacket>();
            rm->eid = a->eid;
            for (auto& p : Server::getInstance().playersSnapshotRef()) {
                if (p && p->spawned() && p->getWorld() == this)
                    p->sendPacket(rm);
            }
            continue;
        }

        if (a->stuck) {
            ++a->flight_ticks;
            continue;
        }

        int acx = (int)std::floor(a->x) >> 4;
        int acz = (int)std::floor(a->z) >> 4;
        if (chunks_.getChunkIfLoaded(acx, acz) == nullptr)
            continue;
        ++a->flight_ticks;

        // Client motion freeze: once the arrow comes near a CREATIVE
        // player, the client's known velocity is forced to zero so a
        // client tick between packet bursts can never dead-reckon the
        // arrow model into that hitbox. A touch renders a local hurt
        // flash the server cannot authorise on creative targets (they
        // take no damage), so the client must only ever see
        // server-streamed positions from here on (sticky for the rest
        // of the flight; visually identical, positions are the same).
        //
        // Survival players are deliberately NOT frozen: their own
        // client only renders the hurt sound + red vignette from its
        // arrow-touch prediction, which needs the real client velocity
        // to carry the arrow across the hitbox (the 0.15.10 client's
        // SetHealth path stamps the vignette fields but never plays a
        // sound, and the protocol has no hurt-sound level event).
        if (!a->client_hold) {
            for (auto& p : Server::getInstance().playersSnapshotRef()) {
                if (!p || !p->spawned() || p->isDead() || p->isPendingRemoval())
                    continue;
                if (p->getWorld() != this)
                    continue;
                if (p->runtimeId() == a->shooter_eid)
                    continue;
                if (!p->isCreative())
                    continue;
                const auto& pp = p->getNextPosition();
                if (a->x >= pp.x - 0.6 - kArrowClientFreezeDist &&
                    a->x <= pp.x + 0.6 + kArrowClientFreezeDist &&
                    a->y >= pp.y - 0.3 - kArrowClientFreezeDist &&
                    a->y <= pp.y + 2.1 + kArrowClientFreezeDist &&
                    a->z >= pp.z - 0.6 - kArrowClientFreezeDist &&
                    a->z <= pp.z + 0.6 + kArrowClientFreezeDist) {
                    a->client_hold = true;
                    break;
                }
            }
        }

        // motionY -= gravity (Arrow: 0.05)
        a->vy -= 0.05;

        double nx = a->x + a->vx;
        double ny = a->y + a->vy;
        double nz = a->z + a->vz;

        // Finds the nearest player whose grown hitbox the given segment
        // enters; nullptr when the segment misses everyone. When outT is
        // given it receives the entry t of the nearest hit. creative_only
        // restricts the scan to creative bodies — used by the one-tick
        // lookahead, whose only job is to end the flight before the
        // client's dead-reckoned step can touch a hitbox the server will
        // never authorise damage on. Survival hitboxes are intentionally
        // invisible to it: the client's own crossing there is the hurt
        // feedback channel.
        auto pickHit = [&](double sx, double sy, double sz, double ex, double ey,
                           double ez, double* outT = nullptr,
                           bool creative_only = false) -> Player* {
            Player* best = nullptr;
            double bestT = 2.0; // t in [0,1] along the segment
            for (auto& p : Server::getInstance().playersSnapshotRef()) {
                if (!p || !p->spawned() || p->isDead())
                    continue;
                if (p->isPendingRemoval())
                    continue;
                if (p->getWorld() != this)
                    continue;
                if (creative_only && !p->isCreative())
                    continue;
                // The shooter is immune to their own arrow: the projectile
                // spawns inside the shooter's own hitbox, so a freshly released
                // (slow or steep) shot would self-hit and show every other
                // player a phantom hurt animation on the shooter.
                if (p->runtimeId() == a->shooter_eid)
                    continue;
                const auto& pp = p->getNextPosition();
                // Player AABB [x-0.3, y, z-0.3]..[x+0.3, y+1.8, z+0.3], grown 0.3.
                double minx = pp.x - 0.6, maxx = pp.x + 0.6;
                double miny = pp.y - 0.3, maxy = pp.y + 2.1;
                double minz = pp.z - 0.6, maxz = pp.z + 0.6;
                if (ex < minx && sx < minx)
                    continue;
                if (ex > maxx && sx > maxx)
                    continue;
                if (ey < miny && sy < miny)
                    continue;
                if (ey > maxy && sy > maxy)
                    continue;
                if (ez < minz && sz < minz)
                    continue;
                if (ez > maxz && sz > maxz)
                    continue;
                // Slab method: t interval where the segment is inside the box.
                double tmin = 0.0, tmax = 1.0;
                bool miss = false;
                const double so[3] = {sx, sy, sz};
                const double sd[3] = {ex - sx, ey - sy, ez - sz};
                const double blo[3] = {minx, miny, minz};
                const double bhi[3] = {maxx, maxy, maxz};
                for (int ax = 0; ax < 3; ++ax) {
                    if (std::fabs(sd[ax]) < 1e-12) {
                        if (so[ax] < blo[ax] || so[ax] > bhi[ax]) {
                            miss = true;
                            break;
                        }
                        continue;
                    }
                    double t1 = (blo[ax] - so[ax]) / sd[ax];
                    double t2 = (bhi[ax] - so[ax]) / sd[ax];
                    if (t1 > t2)
                        std::swap(t1, t2);
                    if (t1 > tmin)
                        tmin = t1;
                    if (t2 < tmax)
                        tmax = t2;
                    if (tmin > tmax) {
                        miss = true;
                        break;
                    }
                }
                if (miss || tmin > bestT)
                    continue;
                bestT = tmin;
                best = p.get();
                if (outT)
                    *outT = tmin;
            }
            return best;
        };

        // Same segment-vs-grown-box scan for world mobs (the generic AI
        // collision box, grown like the player's). Dying bodies are not
        // targets — the death window owns them, same rule the melee
        // resolver applies.
        auto pickMobHit = [&](double sx, double sy, double sz, double ex, double ey,
                              double ez) -> world::MobEntity* {
            world::MobEntity* best = nullptr;
            double bestT = 2.0; // t in [0,1] along the segment
            for (world::MobEntity* m : mob_scan) {
                if (!m || m->death_tick != 0 || m->health <= 0.0f)
                    continue;
                // The shooter is immune to its own arrow — the projectile
                // spawns at the shooter's eye line, INSIDE its own grown
                // box, so without this skip a skeleton would take its
                // first shot in the chest every time (the same rule the
                // player scan applies to the human shooter above).
                if (m->eid == a->shooter_eid)
                    continue;
                // Mob AABB [x-0.3, y, z-0.3]..[x+0.3, y+1.8, z+0.3], grown 0.3.
                double minx = m->x - 0.6, maxx = m->x + 0.6;
                double miny = m->y - 0.3, maxy = m->y + 2.1;
                double minz = m->z - 0.6, maxz = m->z + 0.6;
                if (ex < minx && sx < minx)
                    continue;
                if (ex > maxx && sx > maxx)
                    continue;
                if (ey < miny && sy < miny)
                    continue;
                if (ey > maxy && sy > maxy)
                    continue;
                if (ez < minz && sz < minz)
                    continue;
                if (ez > maxz && sz > maxz)
                    continue;
                double tmin = 0.0, tmax = 1.0;
                bool miss = false;
                const double so[3] = {sx, sy, sz};
                const double sd[3] = {ex - sx, ey - sy, ez - sz};
                const double blo[3] = {minx, miny, minz};
                const double bhi[3] = {maxx, maxy, maxz};
                for (int ax = 0; ax < 3; ++ax) {
                    if (std::fabs(sd[ax]) < 1e-12) {
                        if (so[ax] < blo[ax] || so[ax] > bhi[ax]) {
                            miss = true;
                            break;
                        }
                        continue;
                    }
                    double t1 = (blo[ax] - so[ax]) / sd[ax];
                    double t2 = (bhi[ax] - so[ax]) / sd[ax];
                    if (t1 > t2)
                        std::swap(t1, t2);
                    if (t1 > tmin)
                        tmin = t1;
                    if (t2 < tmax)
                        tmax = t2;
                    if (tmin > tmax) {
                        miss = true;
                        break;
                    }
                }
                if (miss || tmin > bestT)
                    continue;
                bestT = tmin;
                best = m;
            }
            return best;
        };

        // ---- Yaw/pitch from motion (needed by the final burst below) ----
        if (!a->stuck) {
            double fh = std::sqrt(a->vx * a->vx + a->vz * a->vz);
            a->yaw = (float)(std::atan2(a->vx, a->vz) * 180.0 / 3.14159265358979323846);
            a->pitch = (float)(std::atan2(a->vy, fh) * 180.0 / 3.14159265358979323846);
        }

        Player* hit = pickHit(a->x, a->y, a->z, nx, ny, nz);
        // Mobs are only scanned when no player was hit this step: the
        // player path keeps its one-tick lookahead phantom-flash rules
        // untouched, and a mob standing between players loses the race
        // (the same priority the melee resolver applies).
        world::MobEntity* mobHit = nullptr;
        if (!hit && !mob_scan.empty())
            mobHit = pickMobHit(a->x, a->y, a->z, nx, ny, nz);
        bool lookaheadHit = false;
        double entryT = 1.0;
        if (!hit && !mobHit) {
            // One-tick lookahead, CREATIVE bodies only: the client advances
            // the arrow one step past the last streamed position while the
            // removal packet is still in flight, and that local step would
            // render a hurt flash no server damage justifies on a creative
            // target. Ending the flight as soon as the NEXT step would touch
            // a creative body keeps every client-known position plus one
            // motion step clear of that hitbox. Survival bodies stay
            // invisible here on purpose — their own client crossing the
            // hitbox is what renders the hurt sound + red flash.
            double lx = nx + a->vx;
            double ly = ny + a->vy - 0.05;
            double lz = nz + a->vz;
            hit = pickHit(nx, ny, nz, lx, ly, lz, &entryT, /*creative_only=*/true);
            lookaheadHit = hit != nullptr;
        }
        if (hit) {
            double speed = std::sqrt(a->vx * a->vx + a->vy * a->vy + a->vz * a->vz);
            float dmg = std::ceil(speed * a->damage);
            if (a->critical) {
                // damage += rand(0, (int)(damage / 2) + 1);
                dmg += (float)(std::rand() % ((int)(dmg / 2) + 2));
            }
            Player* shooter = nullptr;
            for (auto& p : Server::getInstance().playersSnapshotRef()) {
                if (p && p->runtimeId() == a->shooter_eid) {
                    shooter = p.get();
                    break;
                }
            }
            // Cancellable hit (F4): cancelling takes the arrow out of
            // the air without running the damage pipeline.
            {
                event::entity::ProjectileHitEvent hev(hit, a->shooter_eid, nx, ny, nz, dmg);
                event::EventManager::get().call(hev);
                if (hev.isCancelled()) {
                    a->taken = true;
                    continue;
                }
            }
            auto applied =
                shooter ? hit->damageByEntity(dmg, shooter, event::entity::DamageCause::PROJECTILE)
                        : hit->damage(dmg, event::entity::DamageCause::PROJECTILE);

            a->taken = true;
            if (applied == cursestone::entity::DamageApply::HURT) {
                // The full hurt feedback (EntityEvent(HURT) with the real
                // eid to every viewer incl. the victim, plus SetHealth for
                // the vignette) already went out from the victim's
                // onHealthChanged; the arrow pipeline adds the era
                // knockback — the hurt chain shoves the victim off the
                // arrow's flight line, without it a body only loses
                // health and the hit feels like nothing.
                hit->applyKnockbackFrom(a->x, a->z);

                // ...and keeps the arrow alive client-side for two more
                // ticks (the removal broadcast rides the tail countdown
                // below). The victim's own client still holds a live arrow
                // with its real velocity and its next simulation step
                // crosses the hitbox — that local touch is the only
                // channel the 0.15.10 client renders the hurt sound + red
                // flash through on the body the player controls.
                // Streaming nothing in between leaves the client's last
                // known position + velocity untouched, so its own physics
                // land the touch exactly like vanilla.
                a->remove_delay = 2;
                continue;
            }

            if (lookaheadHit) {
                // Creative suppression: the last client-visible position
                // and motion go out in the SAME packet burst as the
                // removal (nx is always outside the grown hitbox), so the
                // client's own next simulation step can never land inside
                // the victim between packets. Motion is frozen to zero:
                // with no client-known velocity there is nothing to
                // dead-reckon with, under any packet gap.
                int32_t fcx = (int32_t)std::floor(nx) >> 4;
                int32_t fcz = (int32_t)std::floor(nz) >> 4;
                auto mv = std::make_shared<network::protocol::MoveEntityPacket>();
                mv->eid = a->eid;
                mv->x = (float)nx;
                mv->y = (float)ny;
                mv->z = (float)nz;
                mv->yaw = a->yaw;
                mv->headYaw = a->yaw;
                mv->pitch = a->pitch;
                auto mo = std::make_shared<network::protocol::SetEntityMotionPacket>();
                mo->entities.push_back({a->eid, 0.0f, 0.0f, 0.0f});
                for (auto& p : Server::getInstance().playersSnapshotRef()) {
                    if (!p || !p->spawned() || p->getWorld() != this)
                        continue;
                    if (!p->canSeeBlock(fcx, fcz))
                        continue;
                    p->sendPacket(mv);
                    p->sendPacket(mo);
                }
            } else {
                // Direct hit on a creative body (the segment entered a box
                // this tick): no server damage was authorised, so the
                // client velocity freezes in the removal burst; a client
                // tick between packets then cannot advance the arrow
                // deeper while it vanishes.
                auto mo = std::make_shared<network::protocol::SetEntityMotionPacket>();
                mo->entities.push_back({a->eid, 0.0f, 0.0f, 0.0f});
                for (auto& p : Server::getInstance().playersSnapshotRef()) {
                    if (!p || !p->spawned() || p->getWorld() != this)
                        continue;
                    p->sendPacket(mo);
                }
            }
            auto rm = std::make_shared<network::protocol::RemoveEntityPacket>();
            rm->eid = a->eid;
            for (auto& p : Server::getInstance().playersSnapshotRef()) {
                if (p && p->spawned() && p->getWorld() == this)
                    p->sendPacket(rm);
            }
            continue;
        }
        if (mobHit) {
            // Arrow into a world mob: the mob pipeline fires the
            // cancellable event and broadcasts the hurt flash / death
            // itself. No SetHealthPacket exists for a mob — its health
            // bar is not client-rendered.
            double speed = std::sqrt(a->vx * a->vx + a->vy * a->vy + a->vz * a->vz);
            float dmg = std::ceil(speed * a->damage);
            if (a->critical) {
                dmg += (float)(std::rand() % ((int)(dmg / 2) + 2));
            }
            Player* shooter = nullptr;
            for (auto& p : Server::getInstance().playersSnapshotRef()) {
                if (p && p->runtimeId() == a->shooter_eid) {
                    shooter = p.get();
                    break;
                }
            }
            if (shooter)
                damageMob(mobHit->eid, dmg, shooter, event::entity::DamageCause::PROJECTILE);
            else
                damageMob(mobHit->eid, dmg, nullptr, event::entity::DamageCause::PROJECTILE);

            // The arrow is consumed either way (a plugin-cancelled hit
            // claims the arrow exactly like a player hit does) and gets
            // the same freeze-and-remove burst: it stops AT the mob,
            // one motion step clear of its box.
            a->taken = true;
            int32_t fcx = (int32_t)std::floor(nx) >> 4;
            int32_t fcz = (int32_t)std::floor(nz) >> 4;
            auto mv = std::make_shared<network::protocol::MoveEntityPacket>();
            mv->eid = a->eid;
            mv->x = (float)nx;
            mv->y = (float)ny;
            mv->z = (float)nz;
            mv->yaw = a->yaw;
            mv->headYaw = a->yaw;
            mv->pitch = a->pitch;
            auto mo = std::make_shared<network::protocol::SetEntityMotionPacket>();
            mo->entities.push_back({a->eid, 0.0f, 0.0f, 0.0f});
            for (auto& p : Server::getInstance().playersSnapshotRef()) {
                if (!p || !p->spawned() || p->getWorld() != this)
                    continue;
                if (!p->canSeeBlock(fcx, fcz))
                    continue;
                p->sendPacket(mv);
                p->sendPacket(mo);
            }
            auto mrm = std::make_shared<network::protocol::RemoveEntityPacket>();
            mrm->eid = a->eid;
            for (auto& p : Server::getInstance().playersSnapshotRef()) {
                if (p && p->spawned() && p->getWorld() == this)
                    p->sendPacket(mrm);
            }
            continue;
        }

        double maxStep = std::max(std::fabs(a->vx), std::max(std::fabs(a->vy), std::fabs(a->vz)));
        int steps = (int)std::ceil(maxStep / 0.5);
        if (steps < 1)
            steps = 1;
        if (steps > 8)
            steps = 8;
        bool collided = false;
        int hitStep = 0;
        for (int i = 1; i <= steps; ++i) {
            double sx = a->x + a->vx * ((double)i / steps);
            double sy = a->y + a->vy * ((double)i / steps);
            double sz = a->z + a->vz * ((double)i / steps);
            if (dropBlockSolid(
                    getBlockId((int)std::floor(sx), (int)std::floor(sy), (int)std::floor(sz)))) {
                collided = true;
                hitStep = i;
                break;
            }
        }
        if (collided) {
            double tFree = (double)(hitStep - 1) / steps;
            double tHit = (double)hitStep / steps;
            for (int k = 0; k < 8; ++k) {
                double tm = 0.5 * (tFree + tHit);
                if (dropBlockSolid(getBlockId((int)std::floor(a->x + a->vx * tm),
                                              (int)std::floor(a->y + a->vy * tm),
                                              (int)std::floor(a->z + a->vz * tm)))) {
                    tHit = tm;
                } else {
                    tFree = tm;
                }
            }
            double fh0 = std::sqrt(a->vx * a->vx + a->vz * a->vz);
            a->yaw = (float)(std::atan2(a->vx, a->vz) * 180.0 / 3.14159265358979323846);
            a->pitch = (float)(std::atan2(a->vy, fh0) * 180.0 / 3.14159265358979323846);
            a->x += a->vx * tFree;
            a->y += a->vy * tFree;
            a->z += a->vz * tFree;
            a->stuck = true;
            a->vx = a->vy = a->vz = 0.0;
        } else {
            a->x = nx;
            a->y = ny;
            a->z = nz;
        }

        // Void / build-limit despawn.
        if (a->y < 0.0 || a->y > 260.0) {
            a->taken = true;
            auto rm = std::make_shared<network::protocol::RemoveEntityPacket>();
            rm->eid = a->eid;
            for (auto& p : Server::getInstance().playersSnapshotRef()) {
                if (p && p->spawned() && p->getWorld() == this)
                    p->sendPacket(rm);
            }
            continue;
        }

        if (a->critical && !a->stuck) {
            particle::GenericParticle cp(
                particle::PARTICLE_CRITICAL,
                Position(a->x + 0.25 + ((std::rand() % 201) - 100) / 500.0,
                         a->y + 0.25 + ((std::rand() % 201) - 100) / 500.0,
                         a->z + 0.25 + ((std::rand() % 201) - 100) / 500.0),
                2);
            addParticle(cp);
        }

        // ---- updateMovement():  Entity::updateMovement() thresholds ----
        auto sq = [](double v) {
            return v * v;
        };
        double dpos = sq(a->x - a->lx) + sq(a->y - a->ly) + sq(a->z - a->lz);
        double drot = sq((double)a->yaw - a->lyaw) + sq((double)a->pitch - a->lpitch);
        double dmot = sq(a->vx - a->lmx) + sq(a->vy - a->lmy) + sq(a->vz - a->lmz);
        double vlen2 = a->vx * a->vx + a->vy * a->vy + a->vz * a->vz;

        bool sendMove =
            collided || dpos > 0.04 || (drot > 2.25 && dmot > 0.0001 && vlen2 <= 0.00001);
        bool sendMotion = collided || dmot > 0.0025 || (dmot > 0.0001 && vlen2 <= 0.0001);
        // Frozen flight: near a player the client velocity stays zero and
        // MoveEntity positions become the only motion source, so both
        // packets must stream every tick.
        if (a->client_hold) {
            sendMove = true;
            sendMotion = true;
        }
        if (!sendMove && !sendMotion)
            continue;

        int32_t vcx = (int32_t)std::floor(a->x) >> 4;
        int32_t vcz = (int32_t)std::floor(a->z) >> 4;

        if (sendMove) {
            a->lx = a->x;
            a->ly = a->y;
            a->lz = a->z;
            a->lyaw = a->yaw;
            a->lpitch = a->pitch;

            auto mv = std::make_shared<network::protocol::MoveEntityPacket>();
            mv->eid = a->eid;
            mv->x = (float)a->x;
            mv->y = (float)a->y;
            mv->z = (float)a->z;
            mv->yaw = a->yaw;
            mv->headYaw = a->yaw;
            mv->pitch = a->pitch;
            for (auto& p : Server::getInstance().playersSnapshotRef()) {
                if (!p || !p->spawned() || p->getWorld() != this)
                    continue;
                if (!p->canSeeBlock(vcx, vcz))
                    continue;
                p->sendPacket(mv);
            }
        }

        if (sendMotion) {
            // Near a player the client must never hold a real velocity:
            // dead-reckoning from it could touch a hitbox between bursts.
            double smx = a->client_hold ? 0.0 : a->vx;
            double smy = a->client_hold ? 0.0 : a->vy;
            double smz = a->client_hold ? 0.0 : a->vz;
            a->lmx = smx;
            a->lmy = smy;
            a->lmz = smz;

            auto mo = std::make_shared<network::protocol::SetEntityMotionPacket>();
            mo->entities.push_back({a->eid, (float)smx, (float)smy, (float)smz});
            for (auto& p : Server::getInstance().playersSnapshotRef()) {
                if (!p || !p->spawned() || p->getWorld() != this)
                    continue;
                if (!p->canSeeBlock(vcx, vcz))
                    continue;
                p->sendPacket(mo);
            }
        }
    }

    {
        std::lock_guard<std::mutex> lk(arrows_mtx_);
        for (auto it = arrows_.begin(); it != arrows_.end();) {
            ArrowEntity* a = it->second.get();
            if (!a || !a->taken) {
                ++it; // Still flying or stuck: keep ticking it.
                continue;
            }
            // Survival hits hold the removal broadcast for remove_delay
            // ticks so the victim's own client can still cross the hitbox
            // with its dead-reckoned arrow while the entity is live there
            // (the local touch renders the hurt sound + red flash). At
            // zero the removal goes out and the record drops. Everything
            // else already broadcast its removal at the hit site and
            // erases straight away.
            if (a->remove_delay > 0) {
                --a->remove_delay;
                if (a->remove_delay > 0) {
                    ++it;
                    continue;
                }
                auto rm = std::make_shared<network::protocol::RemoveEntityPacket>();
                rm->eid = a->eid;
                for (auto& p : Server::getInstance().playersSnapshotRef()) {
                    if (p && p->spawned() && p->getWorld() == this)
                        p->sendPacket(rm);
                }
            }
            it = arrows_.erase(it);
        }
    }
}

void World::addSplashPotion(SplashPotionEntity p) {
    std::lock_guard<std::mutex> lk(splash_potions_mtx_);
    splash_potions_[p.eid] = std::make_unique<SplashPotionEntity>(p);
}

void World::tickSplashPotions(uint64_t current_tick) {
    std::vector<SplashPotionEntity*> snapshot;
    {
        std::lock_guard<std::mutex> lk(splash_potions_mtx_);
        for (auto& [_, p] : splash_potions_) {
            if (p && !p->taken)
                snapshot.push_back(p.get());
        }
    }
    if (snapshot.empty())
        return;

    for (SplashPotionEntity* p : snapshot) {
        //  > 1200 breaks the bottle wherever it is.
        if (current_tick - p->spawn_tick > 1200) {
            p->taken = true;
            continue;
        }
        int pcx = (int)std::floor(p->x) >> 4;
        int pcz = (int)std::floor(p->z) >> 4;
        if (chunks_.getChunkIfLoaded(pcx, pcz) == nullptr)
            continue;

        // Vanilla ThrownPotion physics (0.15.10 binary overrides): gravity
        // 0.05 per tick (getGravity = 0x3D4CCCCD), drag 0.99 on all
        // components (0.8 while inside water — Throwable::normalTick
        // branch literals 0x3F7D70A4 / 0x3F4CCCCD).
        p->vy -= 0.05;
        int wblk = getBlockId((int)std::floor(p->x), (int)std::floor(p->y),
                              (int)std::floor(p->z));
        double drag = (wblk == block::WATER || wblk == block::FLOWING_WATER) ? 0.8 : 0.99;
        p->vx *= drag;
        p->vy *= drag;
        p->vz *= drag;

        double nx = p->x + p->vx;
        double ny = p->y + p->vy;
        double nz = p->z + p->vz;

        bool broke = false;
        for (auto& pl : Server::getInstance().playersSnapshotRef()) {
            if (!pl || !pl->spawned() || pl->isDead() || pl->isPendingRemoval())
                continue;
            if (pl->getWorld() != this)
                continue;
            // The thrower cannot break its own bottle for 5 ticks.
            if (pl->runtimeId() == p->shooter_eid && current_tick - p->spawn_tick < 5)
                continue;
            const auto& pp = pl->getNextPosition();
            if (nx >= pp.x - 0.6 && nx <= pp.x + 0.6 && ny >= pp.y - 0.3 && ny <= pp.y + 2.1 &&
                nz >= pp.z - 0.6 && nz <= pp.z + 0.6) {
                broke = true;
                break;
            }
        }

        if (!broke) {
            double maxStep = std::max(std::fabs(p->vx), std::max(std::fabs(p->vy), std::fabs(p->vz)));
            int steps = (int)std::ceil(maxStep / 0.5);
            if (steps < 1)
                steps = 1;
            if (steps > 8)
                steps = 8;
            for (int i = 1; i <= steps; ++i) {
                double sx = p->x + p->vx * ((double)i / steps);
                double sy = p->y + p->vy * ((double)i / steps);
                double sz = p->z + p->vz * ((double)i / steps);
                if (dropBlockSolid(getBlockId((int)std::floor(sx), (int)std::floor(sy),
                                              (int)std::floor(sz)))) {
                    broke = true;
                    break;
                }
            }
        }
        // Off-world bottles break too (void / build limit).
        if (ny < 0.0 || ny > 260.0)
            broke = true;

        if (!broke) {
            p->x = nx;
            p->y = ny;
            p->z = nz;
            continue;
        }
        p->taken = true;

        // ---- Splash: particles, area effects, despawn ----
        uint8_t effect_id = 0;
        int duration = 0;
        int amplifier = 0;
        bool has_effect = item::ItemPotion::effectForMeta(p->meta, effect_id, duration, amplifier);
        uint32_t color = entity::Effect::colorOf(
            has_effect ? effect_id : (uint8_t)entity::EFF_WATER_BREATHING);
        // Break event first: the client plays the glass smash and draws the
        // splash swirl from this one packet (data = opaque ARGB color).
        spawnSplashParticles((float)p->x, (float)p->y, (float)p->z, color);
        for (int i = 0; i < 8; ++i) {
            double ox = ((std::rand() % 21) - 10) / 20.0;
            double oy = ((std::rand() % 21) - 10) / 20.0;
            double oz = ((std::rand() % 21) - 10) / 20.0;
            addParticle(world::particle::GenericParticle(
                world::particle::PARTICLE_MOB_SPELL,
                world::Position{p->x + ox, p->y + oy, p->z + oz}, (int32_t)color));
        }
        if (p->meta == 0) {
            // Vanilla water splash: ThrownPotion::onHit routes plain water to
            // _dowseFire (0x00C20F38) — fire blocks around the hit point go
            // out, and burning entities caught in the same volume are
            // extinguished.
            dowseFireAround((float)p->x, (float)p->y, (float)p->z);
            for (auto& pl : Server::getInstance().playersSnapshotRef()) {
                if (!pl || !pl->spawned() || pl->isDead() || pl->isPendingRemoval())
                    continue;
                if (pl->getWorld() != this)
                    continue;
                if (!withinSplashVolume(p->x, p->y, p->z, pl->getNextPosition().x,
                                        pl->getNextPosition().y + 0.9,
                                        pl->getNextPosition().z))
                    continue;
                pl->extinguishFire();
            }
        } else if (has_effect) {
            // Vanilla ThrownPotion::onHit @ 0x00C208B4: the candidate volume
            // is the hit point grown by (4, 2, 4); every living entity inside
            // with dist² < 16 takes the effect, with the splash base of ¾ of
            // the drinkable duration (MobEffectInstance::getSplashDuration
            // @ 0x00BA5C34) scaled per entity by (1 − dist/4) with +0.5
            // rounding (the 16.0 / -0.25 / 0.5 constant set of the loop).
            // Instant effects (healing/harming splash, the classic PvP tool)
            // land at full strength: their one-tick duration would collapse
            // to zero under the scaling, and the vanilla instant path applies
            // through applyInstantaneousEffect regardless of duration.
            bool instant = entity::Effect::isInstant(effect_id);
            int base = instant ? 1 : (int)((float)duration * 0.75f);
            if (base > 0) {
                for (auto& pl : Server::getInstance().playersSnapshotRef()) {
                    if (!pl || !pl->spawned() || pl->isDead() || pl->isPendingRemoval())
                        continue;
                    if (pl->getWorld() != this)
                        continue;
                    const auto& pp = pl->getNextPosition();
                    double dx = pp.x - p->x;
                    double dy = (pp.y + 0.9) - p->y; // torso distance
                    double dz = pp.z - p->z;
                    if (!withinSplashVolume(p->x, p->y, p->z, pp.x, pp.y + 0.9, pp.z))
                        continue;
                    double d2 = dx * dx + dy * dy + dz * dz;
                    if (!instant && d2 >= 16.0)
                        continue;
                    int k = instant
                                ? 1
                                : (int)((1.0f - (float)std::sqrt(d2) * 0.25f) * base +
                                        0.5f);
                    if (k <= 0)
                        continue;
                    pl->addEffect(std::make_shared<entity::Effect>(
                        entity::Effect::create(effect_id, k, amplifier)));
                }
                // Mobs stand in the same volume: every Mob in the candidate
                // box takes the effect (Level::getEntities, not just players).
                std::vector<std::pair<int64_t, std::array<double, 3>>> candidates;
                {
                    std::lock_guard<std::mutex> lk(mobs_mtx_);
                    for (auto& [meid, m] : mobs_) {
                        if (!m || m->death_tick != 0)
                            continue;
                        double dx = m->x - p->x;
                        double dy = (m->y + 0.5) - p->y;
                        double dz = m->z - p->z;
                        if (!withinSplashVolume(p->x, p->y, p->z, m->x, m->y + 0.5, m->z))
                            continue;
                        double d2 = dx * dx + dy * dy + dz * dz;
                        if (!instant && d2 >= 16.0)
                            continue;
                        candidates.push_back({meid, {dx, dy, dz}});
                    }
                }
                for (auto& [meid, d] : candidates) {
                    double d2 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
                    int k = instant ? 1
                                    : (int)((1.0f - (float)std::sqrt(d2) * 0.25f) *
                                                base +
                                            0.5f);
                    if (k <= 0)
                        continue;
                    addMobEffect(meid, std::make_shared<entity::Effect>(
                                           entity::Effect::create(effect_id, k, amplifier)));
                }
            }
        }
        auto rm = std::make_shared<network::protocol::RemoveEntityPacket>();
        rm->eid = p->eid;
        for (auto& pl : Server::getInstance().playersSnapshotRef()) {
            if (pl && pl->spawned() && pl->getWorld() == this)
                pl->sendPacket(rm);
        }
    }

    // Drop consumed records (same shape as the arrows sweep).
    {
        std::lock_guard<std::mutex> lk(splash_potions_mtx_);
        for (auto it = splash_potions_.begin(); it != splash_potions_.end();) {
            if (it->second && it->second->taken)
                it = splash_potions_.erase(it);
            else
                ++it;
        }
    }
}

// Vanilla ThrownPotion::onHit candidate test: the hit point grown by
// (4, 2, 4). The distance² < 16 cut happens per entity on top of this box.
bool World::withinSplashVolume(double px, double py, double pz, double ex, double ey,
                               double ez) {
    return ex >= px - 4.0 && ex <= px + 4.0 && ey >= py - 2.0 && ey <= py + 2.0 &&
           ez >= pz - 4.0 && ez <= pz + 4.0;
}

// Vanilla ThrownPotion::_dowseFire (0x00C20F38): a water splash clears the
// burning blocks at the hit position, its four horizontal neighbours and the
// cell above (the five setBlock calls of the disassembly).
void World::dowseFireAround(float x, float y, float z) {
    const int bx = (int)std::floor(x);
    const int by = (int)std::floor(y);
    const int bz = (int)std::floor(z);
    static constexpr int kDx[4] = {1, -1, 0, 0};
    static constexpr int kDz[4] = {0, 0, 1, -1};
    for (int i = 0; i < 4; ++i) {
        int px = bx + kDx[i], pz = bz + kDz[i];
        if (getBlockId(px, by, pz) == block::FIRE)
            setBlock(px, by, pz, block::AIR, 0);
    }
    if (getBlockId(bx, by, bz) == block::FIRE)
        setBlock(bx, by, bz, block::AIR, 0);
    if (getBlockId(bx, by + 1, bz) == block::FIRE)
        setBlock(bx, by + 1, bz, block::AIR, 0);
}

// ===== Vanilla experience entities (MCPE 0.15.10 binary) =====

// Canonical orb value ladder from ExperienceOrb::spawnOrbs @ 0x00be8864:
// remaining > 2476 → 2477, > 1236 → 1237, > 616 → 617, > 306 → 307,
// > 148 → 149, > 72 → 73, > 36 → 37, > 16 → 17, > 6 → 7, > 2 → 3, else 1.
// The caller loops value-=piece until the total drains (2 → 1+1, 5 → 3+1+1).
static int xpOrbValueFor(int remaining) {
    if (remaining > 2476)
        return 2477;
    if (remaining > 1236)
        return 1237;
    if (remaining > 616)
        return 617;
    if (remaining > 306)
        return 307;
    if (remaining > 148)
        return 149;
    if (remaining > 72)
        return 73;
    if (remaining > 36)
        return 37;
    if (remaining > 16)
        return 17;
    if (remaining > 6)
        return 7;
    if (remaining > 2)
        return 3;
    return 1;
}

// Broadcasts one RemoveEntityPacket to every viewer of this world.
static void broadcastRemoveEntity(const std::vector<std::shared_ptr<Player>>& players,
                                  int64_t eid, World* self) {
    auto rm = std::make_shared<network::protocol::RemoveEntityPacket>();
    rm->eid = eid;
    for (auto& pl : players) {
        if (!pl) continue;
        if (!pl->spawned() || pl->isPendingRemoval() || pl->getWorld() != self)
            continue;
        pl->sendPacket(rm);
    }
}

// Registers an already-built orb record and sends its spawn packets to all
// viewers: AddEntityPacket (type 69) with the carried value in metadata
// index 11 (TYPE_INT — SynchedEntityData::getInt(11) sizes the client icon)
// plus the motion packet.
void World::addExperienceOrb(ExperienceOrbEntity p) {
    auto add = std::make_shared<network::protocol::AddEntityPacket>();
    add->eid = p.eid;
    add->type = network::protocol::AddEntityPacket::TYPE_XP_ORB;
    add->x = (float)p.x;
    add->y = (float)p.y;
    add->z = (float)p.z;
    add->speedX = (float)p.vx;
    add->speedY = (float)p.vy;
    add->speedZ = (float)p.vz;
    add->yaw = p.yaw;
    network::protocol::SetEntityDataPacket::Entry val;
    val.index = network::protocol::SetEntityDataPacket::PROP_XP_ORB_VALUE;
    val.type = network::protocol::SetEntityDataPacket::TYPE_INT;
    val.ival = p.value;
    add->metadata.push_back(val);

    auto motion = std::make_shared<network::protocol::SetEntityMotionPacket>();
    motion->entities.push_back({p.eid, (float)p.vx, (float)p.vy, (float)p.vz});

    auto players = Server::getInstance().playersSnapshotRef();
    for (auto& pl : players) {
        if (!pl || !pl->spawned() || pl->isPendingRemoval())
            continue;
        if (pl->getWorld() != this)
            continue;
        pl->sendPacket(add);
        pl->sendPacket(motion);
    }

    std::lock_guard<std::mutex> lk(xp_orbs_mtx_);
    xp_orbs_[p.eid] = std::make_unique<ExperienceOrbEntity>(p);
}

// Splits @p total points into canonical orb pieces and spawns them at the
// position (ExperienceOrb::spawnOrbs @ 0x00be8864 server path: while the
// remaining count drains, each piece takes the ladder value for the
// remainder and a new ExperienceOrb joins the level).
//
// Initial motion comes from the vanilla constructor itself
// (ExperienceOrb::ExperienceOrb(BlockSource&, Vec3 const&, int, Player*) @
// 0x00be7c38): every orb draws its own numbers from Level::getRandom() —
// X/Z = rand01 * 0.4 - 0.2 (literals 0x3ECCCCCD / 0xBE4CCCCD), Y =
// rand01 * 0.4 (the upward hop) and yaw = rand01 * 360.0 (0x43B40000).
// Without that per-orb draw every piece spawns frozen on the same spot.
void World::spawnXPOrbs(double x, double y, double z, int total) {
    // Same uniform [0, 1) source the other entity spawns use.
    auto rand01 = []() {
        return (double)std::rand() / ((double)RAND_MAX + 1.0);
    };
    int remaining = total;
    int guard = 0;
    while (remaining > 0 && guard++ < 64) {
        int piece = xpOrbValueFor(remaining);
        if (piece <= 0)
            break;
        ExperienceOrbEntity orb;
        orb.eid = Server::getInstance().allocateEid();
        orb.x = x;
        orb.y = y;
        orb.z = z;
        orb.vx = rand01() * 0.4 - 0.2;
        orb.vy = rand01() * 0.4;
        orb.vz = rand01() * 0.4 - 0.2;
        orb.yaw = (float)(rand01() * 360.0);
        orb.value = piece;
        orb.spawn_tick = Server::getInstance().getCurrentTick();
        addExperienceOrb(orb);
        remaining -= piece;
    }
}

// One orb tick, straight from ExperienceOrb::normalTick @ 0x00be7e70 +
// playerTouch @ 0x00be8688: lifetime 6000, gravity -0.04, water buoyancy
// +0.2, horizontal drag 0.98 x block friction (0.588 default), attraction
// to the nearest player within 8 blocks (delta/8, (1-len)^2, no extra
// factor), pickup with the 2-tick XpTakeDelay gate, event 1051 sound.
void World::tickExperienceOrbs(uint64_t current_tick) {
    std::vector<ExperienceOrbEntity*> snapshot;
    {
        std::lock_guard<std::mutex> lk(xp_orbs_mtx_);
        for (auto& [_, o] : xp_orbs_) {
            if (o && !o->taken)
                snapshot.push_back(o.get());
        }
    }
    if (snapshot.empty())
        return;
    auto players = Server::getInstance().playersSnapshotRef();

    for (ExperienceOrbEntity* o : snapshot) {
        // Lifetime: ExperienceOrb::LIFETIME = 6000 ticks (0x0154793c).
        o->age += 1;
        if (o->age >= 6000) {
            o->taken = true;
            broadcastRemoveEntity(players, o->eid, this);
            continue;
        }
        int pcx = (int)std::floor(o->x) >> 4;
        int pcz = (int)std::floor(o->z) >> 4;
        if (chunks_.getChunkIfLoaded(pcx, pcz) == nullptr)
            continue; // Frozen while its chunk is out of range.

        // Gravity -0.04 per tick; water buoyancy lifts the orb to +0.2
        // (Material::isType(6) branch).
        o->vy -= 0.04;
        int bx = (int)std::floor(o->x);
        int by = (int)std::floor(o->y);
        int bz = (int)std::floor(o->z);
        uint8_t at = getBlockId(bx, by, bz);
        if (at == block::WATER || at == block::FLOWING_WATER) {
            o->vy = 0.2;
        }
        // Horizontal drag 0.98 x block friction — the binary's default
        // (stone-like) product is the 0.588 literal; vertical damp 0.98.
        o->vx *= 0.588;
        o->vz *= 0.588;
        o->vy *= 0.98;

        // Attraction: re-acquire the followed player when the link is stale
        // (every ~20+rand(100) ticks), gone, or beyond 64 (8^2) distance.
        Player* target = nullptr;
        {
            uint32_t rerollAt = o->follow_tick + 20 + (uint32_t)(std::rand() % 100);
            bool stale = (uint32_t)(current_tick & 0xFFFFFFFFu) >= rerollAt;
            for (auto& pl : players) {
                if (!pl || !pl->spawned() || pl->isDead() || pl->isPendingRemoval())
                    continue;
                if (pl->getWorld() != this)
                    continue;
                if (!stale && pl->runtimeId() == o->follow_eid) {
                    const auto& pp = pl->getNextPosition();
                    double dx = pp.x - o->x, dy = pp.y - o->y, dz = pp.z - o->z;
                    if (dx * dx + dy * dy + dz * dz <= 64.0)
                        target = pl.get();
                    break;
                }
            }
            if (!target) {
                double best = 64.0;
                for (auto& pl : players) {
                    if (!pl || !pl->spawned() || pl->isDead() || pl->isPendingRemoval())
                        continue;
                    if (pl->getWorld() != this)
                        continue;
                    const auto& pp = pl->getNextPosition();
                    double dx = pp.x - o->x, dy = pp.y - o->y, dz = pp.z - o->z;
                    double d2 = dx * dx + dy * dy + dz * dz;
                    if (d2 <= best) {
                        best = d2;
                        target = pl.get();
                    }
                }
                if (target)
                    o->follow_tick = o->age;
            }
            if (target)
                o->follow_eid = target->runtimeId();
            else
                o->follow_eid = 0;
        }

        if (target) {
            // Verified attraction formula (0x00be8194): delta toward the
            // player's eye line scaled by 1/8; c = 1 - len; when positive,
            // motion += delta/len * c^2 per axis.
            const auto& pp = target->getNextPosition();
            double dx = (pp.x - o->x) / 8.0;
            double dy = (pp.y + 1.62 - o->y) / 8.0;
            double dz = (pp.z - o->z) / 8.0;
            double len = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (len > 1e-6) {
                double c = 1.0 - len;
                if (c > 0.0) {
                    c *= c;
                    o->vx += dx / len * c;
                    o->vy += dy / len * c;
                    o->vz += dz / len * c;
                }
            }
        }

        // Integrate with a simple solid-block stop (the orb never tunnels
        // at these speeds; vanilla moves through Entity::move with
        // sub-steps — the block contact freezes the velocity component).
        double nx = o->x + o->vx;
        double ny = o->y + o->vy;
        double nz = o->z + o->vz;
        if (dropBlockSolid(getBlockId((int)std::floor(nx), (int)std::floor(o->y),
                                      (int)std::floor(o->z))))
            o->vx = 0.0, nx = o->x;
        if (dropBlockSolid(getBlockId((int)std::floor(o->x), (int)std::floor(ny),
                                      (int)std::floor(o->z))))
            o->vy = 0.0, ny = o->y;
        if (dropBlockSolid(getBlockId((int)std::floor(o->x), (int)std::floor(o->y),
                                      (int)std::floor(nz))))
            o->vz = 0.0, nz = o->z;
        o->x = nx;
        o->y = ny;
        o->z = nz;

        // Pickup: AABB touch of the 0.25 orb box against the player box
        // (half width 0.3 + 0.125, height 1.8 + 0.125), gated by the
        // 2-tick XpTakeDelay the binary sets on every take.
        if (o->value > 0) {
            for (auto& pl : players) {
                if (!pl || !pl->spawned() || pl->isDead() || pl->isPendingRemoval())
                    continue;
                if (pl->getWorld() != this)
                    continue;
                if (!pl->canTakeXpOrb())
                    continue;
                const auto& pp = pl->getNextPosition();
                if (o->x < pp.x - 0.425 || o->x > pp.x + 0.425)
                    continue;
                if (o->y < pp.y - 0.125 || o->y > pp.y + 1.925)
                    continue;
                if (o->z < pp.z - 0.425 || o->z > pp.z + 0.425)
                    continue;
                // Authoritative grant: the server owns the XP (never the
                // client). Metadata 11 value → Player::addExperience.
                pl->setXpTakeDelay(2);
                pl->addExperience(o->value);
                // "random.orb" pickup sound: LevelEvent 1051 at
                // player.pos + 0.5 (broadcastDimensionEvent @ playerTouch).
                auto snd = std::make_shared<network::protocol::LevelEventPacket>();
                snd->evid = network::protocol::LevelEventPacket::EVENT_SOUND_ORB;
                snd->x = (float)(pp.x + 0.5);
                snd->y = (float)(pp.y + 0.5);
                snd->z = (float)(pp.z + 0.5);
                snd->data = 0;
                for (auto& other : players) {
                    if (!other || !other->spawned() || other->isPendingRemoval())
                        continue;
                    if (other->getWorld() != this)
                        continue;
                    other->sendPacket(snd);
                }
                o->taken = true;
                broadcastRemoveEntity(players, o->eid, this);
                break;
            }
        }
    }

    // Drop consumed records.
    {
        std::lock_guard<std::mutex> lk(xp_orbs_mtx_);
        for (auto it = xp_orbs_.begin(); it != xp_orbs_.end();) {
            if (it->second && it->second->taken)
                it = xp_orbs_.erase(it);
            else
                ++it;
        }
    }
}

void World::addExperienceBottle(ExperienceBottleEntity p) {
    std::lock_guard<std::mutex> lk(xp_bottles_mtx_);
    xp_bottles_[p.eid] = std::make_unique<ExperienceBottleEntity>(p);
}

// Thrown XP bottle tick: the same Throwable physics as the splash potion
// but with the binary constants (gravity 0.05, drag 0.99 / 0.8 in water,
// 1200 tick life). The break routes to Level::potionSplash (particles,
// legacy-era color) and spawns 3..10 XP split into canonical orbs
// (ExperiencePotion::onHit @ 0x00c1c0d0).
void World::tickExperienceBottles(uint64_t current_tick) {
    std::vector<ExperienceBottleEntity*> snapshot;
    {
        std::lock_guard<std::mutex> lk(xp_bottles_mtx_);
        for (auto& [_, p] : xp_bottles_) {
            if (p && !p->taken)
                snapshot.push_back(p.get());
        }
    }
    if (snapshot.empty())
        return;
    auto players = Server::getInstance().playersSnapshotRef();

    for (ExperienceBottleEntity* p : snapshot) {
        //  > 1200 breaks the bottle wherever it is (Throwable::normalTick).
        if (current_tick - p->spawn_tick > 1200) {
            p->taken = true;
            broadcastRemoveEntity(players, p->eid, this);
            continue;
        }
        int pcx = (int)std::floor(p->x) >> 4;
        int pcz = (int)std::floor(p->z) >> 4;
        if (chunks_.getChunkIfLoaded(pcx, pcz) == nullptr)
            continue;

        // Vanilla Throwable physics: gravity 0.05, drag 0.99 on all
        // components, 0.8 while inside water.
        p->vy -= 0.05;
        int wblk = getBlockId((int)std::floor(p->x), (int)std::floor(p->y),
                              (int)std::floor(p->z));
        double drag = (wblk == block::WATER || wblk == block::FLOWING_WATER) ? 0.8 : 0.99;
        p->vx *= drag;
        p->vy *= drag;
        p->vz *= drag;

        double nx = p->x + p->vx;
        double ny = p->y + p->vy;
        double nz = p->z + p->vz;

        bool broke = false;
        // Entity contact: same generous box the splash potion uses (the
        // thrower cannot break its own bottle for 5 ticks).
        for (auto& pl : players) {
            if (!pl || !pl->spawned() || pl->isDead() || pl->isPendingRemoval())
                continue;
            if (pl->getWorld() != this)
                continue;
            if (pl->runtimeId() == p->shooter_eid && current_tick - p->spawn_tick < 5)
                continue;
            const auto& pp = pl->getNextPosition();
            if (nx >= pp.x - 0.6 && nx <= pp.x + 0.6 && ny >= pp.y - 0.3 && ny <= pp.y + 2.1 &&
                nz >= pp.z - 0.6 && nz <= pp.z + 0.6) {
                broke = true;
                break;
            }
        }
        if (!broke) {
            double maxStep = std::max(std::fabs(p->vx), std::max(std::fabs(p->vy), std::fabs(p->vz)));
            int steps = (int)std::ceil(maxStep / 0.5);
            if (steps < 1)
                steps = 1;
            if (steps > 8)
                steps = 8;
            for (int i = 1; i <= steps; ++i) {
                double sx = p->x + p->vx * ((double)i / steps);
                double sy = p->y + p->vy * ((double)i / steps);
                double sz = p->z + p->vz * ((double)i / steps);
                if (dropBlockSolid(getBlockId((int)std::floor(sx), (int)std::floor(sy),
                                              (int)std::floor(sz)))) {
                    broke = true;
                    break;
                }
            }
        }
        if (ny < 0.0 || ny > 260.0)
            broke = true;

        if (!broke) {
            p->x = nx;
            p->y = ny;
            p->z = nz;
            continue;
        }
        p->taken = true;

        // Break effects: Level::potionSplash with the XP green (the exact
        // Color global is unsymbolized in the binary — legacy-era value).
        spawnSplashParticles((float)p->x, (float)p->y, (float)p->z, 0x2E5299u);
        // ExperiencePotion::onHit: spawnOrbs(region, hitPos, 3, 11, null) —
        // total = 3 + rand(8) → 3..10, split into canonical orbs.
        int total = 3 + (std::rand() % 8);
        spawnXPOrbs(p->x, p->y - 0.2, p->z, total);
        broadcastRemoveEntity(players, p->eid, this);
    }

    {
        std::lock_guard<std::mutex> lk(xp_bottles_mtx_);
        for (auto it = xp_bottles_.begin(); it != xp_bottles_.end();) {
            if (it->second && it->second->taken)
                it = xp_bottles_.erase(it);
            else
                ++it;
        }
    }
}

namespace {
// Blended potion tint for a mob's active effect list (the reference
// Entity::recalculateEffectColor weighting: per-effect RGB × (amp+1)).
uint32_t mobBlendedColor(const std::vector<std::shared_ptr<entity::Effect>>& vec) {
    uint32_t r = 0, g = 0, b = 0, count = 0;
    for (const auto& e : vec) {
        uint32_t c = entity::Effect::colorOf((uint8_t)e->id());
        uint32_t w = (uint32_t)(e->amplifier() + 1);
        r += ((c >> 16) & 0xFF) * w;
        g += ((c >> 8) & 0xFF) * w;
        b += (c & 0xFF) * w;
        count += w;
    }
    if (count == 0)
        return 0;
    return ((r / count) << 16) | ((g / count) << 8) | (b / count);
}
} // namespace

// One MobEffectPacket for a mob, delivered to its chunk viewers with the
// vanilla field discipline: REMOVE leaves amplifier/particles/duration at
// zero (ServerPlayer::onEffectRemoved @ 0x00B2CA08).
void World::sendMobEffectToViewers(int64_t eid, int32_t cx, int32_t cz,
                                   const entity::Effect& e, uint8_t event_id) {
    auto pk = std::make_shared<network::protocol::MobEffectPacket>();
    pk->eid = (uint64_t)eid;
    pk->eventId = event_id;
    pk->effectId = (uint8_t)e.id();
    if (event_id == network::protocol::MobEffectPacket::EVENT_REMOVE) {
        pk->amplifier = 0;
        pk->particles = false;
        pk->duration = 0;
    } else {
        pk->amplifier = (uint8_t)e.amplifier();
        pk->particles = true;
        pk->duration = e.duration();
    }
    sendToChunkViewers(this, cx, cz, pk);
}

// Push the blended potion tint (DATA_POTION_COLOR 7 / DATA_POTION_AMBIENT 8)
// so viewers draw the spell swirl around an affected mob.
void World::broadcastMobPotionColor(int64_t eid, int32_t cx, int32_t cz,
                                    const std::vector<std::shared_ptr<entity::Effect>>& vec) {
    auto pk = std::make_shared<network::protocol::SetEntityDataPacket>();
    pk->eid = (uint64_t)eid;
    network::protocol::SetEntityDataPacket::Entry col;
    col.index = network::protocol::SetEntityDataPacket::PROP_POTION_COLOR;
    col.type = network::protocol::SetEntityDataPacket::TYPE_INT;
    col.ival = (int32_t)mobBlendedColor(vec);
    pk->entries.push_back(col);
    network::protocol::SetEntityDataPacket::Entry amb;
    amb.index = network::protocol::SetEntityDataPacket::PROP_POTION_AMBIENT;
    amb.type = network::protocol::SetEntityDataPacket::TYPE_BYTE;
    amb.ival = 0;
    pk->entries.push_back(amb);
    sendToChunkViewers(this, cx, cz, pk);
}

// Apply an effect to a mob with the vanilla replacement rule (the same
// MobEffectInstance::update semantics as Living::addEffect). Instant
// effects land immediately; everything else ticks through tickMobEffects.
// The cancellable EntityEffectEvent fires first, with no lock held.
bool World::addMobEffect(int64_t eid, std::shared_ptr<entity::Effect> e) {
    if (!e || e->isExpired())
        return false;
    int32_t cx = 0, cz = 0, type = 0;
    {
        std::lock_guard<std::mutex> lk(mobs_mtx_);
        auto it = mobs_.find(eid);
        if (it == mobs_.end() || !it->second || it->second->death_tick != 0)
            return false;
        cx = it->second->cx;
        cz = it->second->cz;
        type = it->second->type;
    }
    {
        event::entity::EntityEffectEvent ev(eid, type, (int32_t)e->id(), (int32_t)e->duration(),
                                            (int32_t)e->amplifier());
        event::EventManager::get().call(ev);
        if (ev.isCancelled())
            return false;
    }
    uint8_t id = (uint8_t)e->id();
    bool added = false;
    {
        std::lock_guard<std::mutex> lk(mob_effects_mtx_);
        auto& vec = mob_effects_[eid];
        for (auto& cur : vec) {
            if ((uint8_t)cur->id() != id)
                continue;
            if (e->amplifier() < cur->amplifier())
                return false; // Weaker amplifier: vanilla keeps the running effect.
            if (e->amplifier() == cur->amplifier() &&
                e->duration() <= cur->duration()) {
                sendMobEffectToViewers(eid, cx, cz, *cur,
                                       network::protocol::MobEffectPacket::EVENT_MODIFY);
                return false;
            }
            cur = e;
            added = true;
            sendMobEffectToViewers(eid, cx, cz, *cur,
                                   network::protocol::MobEffectPacket::EVENT_MODIFY);
            broadcastMobPotionColor(eid, cx, cz, vec);
            break;
        }
        if (!added) {
            vec.push_back(e);
            added = true;
            sendMobEffectToViewers(eid, cx, cz, *vec.back(),
                                   network::protocol::MobEffectPacket::EVENT_ADD);
            broadcastMobPotionColor(eid, cx, cz, vec);
        }
    }
    if (entity::Effect::isInstant(id)) {
        int level = e->amplifier() + 1;
        if (id == entity::EFF_INSTANT_HEALTH) {
            healMob(eid, 4.0f * level);
        } else if (id == entity::EFF_INSTANT_DAMAGE) {
            damageMob(eid, 6.0f * level, nullptr, event::entity::DamageCause::MAGIC);
        }
    }
    return true;
}

// Combined Speed/Slowness movement factor for a mob's real motion. The
// vanilla server stacks UUID-keyed attribute modifiers on the mob's
// movementSpeed attribute (Mob::_addSpeedBonus @ 0x00bf7b88); the era
// factors are x(1 + 0.2*(amp+1)) per Speed level and x max(0, 1 -
// 0.15*(amp+1)) per Slowness level. Callers multiply their profile BASE
// by this every tick, so nothing accumulates and the factor decays back
// to 1.0 once the effects expire.
float World::mobSpeedMultiplier(int64_t eid) {
    std::lock_guard<std::mutex> lk(mob_effects_mtx_);
    auto it = mob_effects_.find(eid);
    if (it == mob_effects_.end())
        return 1.0f;
    float factor = 1.0f;
    for (const auto& e : it->second) {
        if (!e || e->isExpired())
            continue;
        if (e->id() == entity::EFF_SPEED)
            factor *= 1.0f + 0.2f * (e->amplifier() + 1);
        else if (e->id() == entity::EFF_SLOWNESS)
            factor *= std::max(0.0f, 1.0f - 0.15f * (e->amplifier() + 1));
    }
    return factor;
}

// Periodic + expiry pass for mob effects. Same shape as Living::tickEffects:
// tick every instance, drop expired ones with a REMOVE broadcast, and apply
// the poison/wither/regeneration behaviors on their interval ticks.
void World::tickMobEffects(uint64_t current_tick) {
    (void)current_tick;
    if (mob_effects_.empty())
        return;
    struct Periodic {
        int64_t eid;
        uint8_t id;
    };
    struct Ended {
        int64_t eid;
        int32_t type;
        uint8_t id;
        int32_t amplifier;
    };
    std::vector<Periodic> periodic;
    std::vector<Ended> ended;
    {
        std::lock_guard<std::mutex> lk(mob_effects_mtx_);
        for (auto it = mob_effects_.begin(); it != mob_effects_.end();) {
            // A mob record that vanished (death window closed, despawn) takes
            // its effects with it — nothing to broadcast to viewers.
            {
                std::lock_guard<std::mutex> lk2(mobs_mtx_);
                if (mobs_.find(it->first) == mobs_.end()) {
                    it = mob_effects_.erase(it);
                    continue;
                }
            }
            auto& vec = it->second;
            if (vec.empty()) {
                it = mob_effects_.erase(it);
                continue;
            }
            bool changed = false;
            std::vector<std::pair<uint8_t, int32_t>> expired_here;
            for (auto vit = vec.begin(); vit != vec.end();) {
                (*vit)->tick();
                if ((*vit)->isExpired()) {
                    expired_here.emplace_back((uint8_t)(*vit)->id(), (*vit)->amplifier());
                    vit = vec.erase(vit);
                    changed = true;
                } else {
                    if ((*vit)->canTick())
                        periodic.push_back({it->first, (uint8_t)(*vit)->id()});
                    ++vit;
                }
            }
            if (changed) {
                // Expiration broadcasts ride the mob's current chunk; the
                // position lookup happens outside the effects mutex.
                int32_t cx = 0, cz = 0, type = 0;
                {
                    std::lock_guard<std::mutex> lk2(mobs_mtx_);
                    auto mit = mobs_.find(it->first);
                    if (mit != mobs_.end() && mit->second) {
                        cx = mit->second->cx;
                        cz = mit->second->cz;
                        type = mit->second->type;
                    }
                }
                for (const auto& gone : expired_here) {
                    sendMobEffectToViewers(
                        it->first, cx, cz, entity::Effect::create(gone.first, 0, 0),
                        network::protocol::MobEffectPacket::EVENT_REMOVE);
                    ended.push_back({it->first, type, gone.first, gone.second});
                }
                broadcastMobPotionColor(it->first, cx, cz, vec);
            }
            ++it;
        }
    }
    // Listeners may call back into the effect API, so the removal events
    // fire with no lock held.
    for (const auto& end : ended) {
        event::EventManager::get().fire<event::entity::EntityEffectRemoveEvent>(
            end.eid, end.type, (int32_t)end.id, end.amplifier, true);
    }
    // Behaviors run without the effects mutex held: damageMob/healMob take
    // mobs_mtx_ themselves.
    for (const auto& pr : periodic) {
        switch (pr.id) {
            case entity::EFF_POISON: {
                // Poison stops at half a heart, exactly like the player path.
                float h = mobHealth(pr.eid);
                if (h > 1.0f)
                    damageMob(pr.eid, 1.0f, nullptr, event::entity::DamageCause::MAGIC);
                break;
            }
            case entity::EFF_WITHER:
                damageMob(pr.eid, 1.0f, nullptr, event::entity::DamageCause::MAGIC);
                break;
            case entity::EFF_REGENERATION: {
                float h = mobHealth(pr.eid);
                float maxh = mobMaxHealthOf(pr.eid);
                if (h > 0.0f && h < maxh)
                    healMob(pr.eid, 1.0f);
                break;
            }
            default:
                break;
        }
    }
}

bool World::removeMobEffect(int64_t eid, uint8_t id) {
    int32_t cx = 0, cz = 0, type = 0;
    {
        std::lock_guard<std::mutex> lk(mobs_mtx_);
        auto it = mobs_.find(eid);
        if (it == mobs_.end() || !it->second)
            return false;
        cx = it->second->cx;
        cz = it->second->cz;
        type = it->second->type;
    }
    int32_t amplifier = 0;
    {
        std::lock_guard<std::mutex> lk(mob_effects_mtx_);
        auto it = mob_effects_.find(eid);
        if (it == mob_effects_.end())
            return false;
        auto& vec = it->second;
        auto vit = std::find_if(vec.begin(), vec.end(), [id](const auto& e) {
            return (uint8_t)e->id() == id;
        });
        if (vit == vec.end())
            return false;
        amplifier = (*vit)->amplifier();
        vec.erase(vit);
        sendMobEffectToViewers(eid, cx, cz, entity::Effect::create(id, 0, 0),
                               network::protocol::MobEffectPacket::EVENT_REMOVE);
        broadcastMobPotionColor(eid, cx, cz, vec);
        if (vec.empty())
            mob_effects_.erase(it);
    }
    event::EventManager::get().fire<event::entity::EntityEffectRemoveEvent>(eid, type, (int32_t)id,
                                                                            amplifier, false);
    return true;
}

void World::clearMobEffects(int64_t eid) {
    int32_t cx = 0, cz = 0, type = 0;
    {
        std::lock_guard<std::mutex> lk(mobs_mtx_);
        auto it = mobs_.find(eid);
        if (it == mobs_.end() || !it->second)
            return;
        cx = it->second->cx;
        cz = it->second->cz;
        type = it->second->type;
    }
    std::vector<std::shared_ptr<entity::Effect>> removed;
    {
        std::lock_guard<std::mutex> lk(mob_effects_mtx_);
        auto it = mob_effects_.find(eid);
        if (it == mob_effects_.end())
            return;
        removed = std::move(it->second);
        mob_effects_.erase(it);
    }
    for (const auto& e : removed) {
        sendMobEffectToViewers(eid, cx, cz, entity::Effect::create((uint8_t)e->id(), 0, 0),
                               network::protocol::MobEffectPacket::EVENT_REMOVE);
    }
    broadcastMobPotionColor(eid, cx, cz, {});
    for (const auto& e : removed) {
        event::EventManager::get().fire<event::entity::EntityEffectRemoveEvent>(
            eid, type, (int32_t)e->id(), (int32_t)e->amplifier(), false);
    }
}

std::vector<entity::Effect> World::mobEffects(int64_t eid) {
    std::vector<entity::Effect> out;
    std::lock_guard<std::mutex> lk(mob_effects_mtx_);
    auto it = mob_effects_.find(eid);
    if (it == mob_effects_.end())
        return out;
    for (const auto& e : it->second)
        if (e && !e->isExpired())
            out.push_back(*e);
    return out;
}

float World::mobHealth(int64_t eid) {
    std::lock_guard<std::mutex> lk(mobs_mtx_);
    auto it = mobs_.find(eid);
    if (it == mobs_.end() || !it->second)
        return 0.0f;
    return it->second->health;
}

float World::mobMaxHealthOf(int64_t eid) {
    std::lock_guard<std::mutex> lk(mobs_mtx_);
    auto it = mobs_.find(eid);
    if (it == mobs_.end() || !it->second)
        return 0.0f;
    return it->second->max_health;
}

void World::healMob(int64_t eid, float amount) {
    if (amount <= 0.0f)
        return;
    std::lock_guard<std::mutex> lk(mobs_mtx_);
    auto it = mobs_.find(eid);
    if (it == mobs_.end() || !it->second || it->second->death_tick != 0)
        return;
    MobEntity& m = *it->second;
    if (m.health <= 0.0f)
        return;
    float target = m.health + amount;
    if (target > m.max_health)
        target = m.max_health;
    if (target != m.health) {
        m.health = target;
        markMobsDirtyLocked(m.cx, m.cz);
    }
}

namespace {

constexpr uint32_t kFallingBlockMaxAge = 600;

} // namespace

bool World::isFallableBlockId(uint8_t id) {
    return fallableBlockId(id);
}

void World::checkFallingSupport(int32_t x, int32_t y, int32_t z) {
    if (y < 0 || y >= 256)
        return;
    if (chunks_.getChunkIfLoaded(x >> 4, z >> 4) == nullptr)
        return;
    uint8_t id = getBlockId(x, y, z);
    // Vanilla TopSnowBlock::neighborChanged — a snow layer with no ground
    // under it pops off right away and spills its snowballs. setBlock
    // re-runs this check one cell up, so a stacked column collapses from
    // the bottom like the reference engine.
    if (id == block::SNOW_LAYER) {
        uint8_t below = (y > 0) ? getBlockId(x, y - 1, z) : (uint8_t)block::AIR;
        if (below == block::AIR || below == block::WATER ||
            below == block::FLOWING_WATER || below == block::LAVA ||
            below == block::FLOWING_LAVA) {
            uint8_t data = getBlockData(x, y, z);
            setBlock(x, y, z, 0, 0);
            sendUpdateBlock(this, x, y, z, 0, 0);
            int layers = (data & 0x07) + 1;
            int count = layers / 2 > 1 ? layers / 2 : 1;
            dropItemAt(x + 0.5, y + 0.25, z + 0.5, item::SNOWBALL, (uint8_t)count, 0);
        }
        return;
    }
    if (!fallableBlockId(id))
        return;
    uint8_t below = (y > 0) ? getBlockId(x, y - 1, z) : (uint8_t)block::AIR;
    if (below != block::AIR && !liquidForFalling(below))
        return;
    spawnFallingBlock(x, y, z);
}

void World::spawnFallingBlock(int32_t bx, int32_t by, int32_t bz) {
    if (by < 0 || by >= 256)
        return;
    if (chunks_.getChunkIfLoaded(bx >> 4, bz >> 4) == nullptr)
        return;
    uint8_t cellId = getBlockId(bx, by, bz);
    if (!fallableBlockId(cellId))
        return;
    uint8_t cellData = getBlockData(bx, by, bz);

    int64_t eid = cursestone::Server::getInstance().allocateEid();

    setBlock(bx, by, bz, 0, 0);
    sendUpdateBlock(this, bx, by, bz, 0, 0);

    FallingBlockEntity fb;
    fb.eid = eid;
    fb.blockId = cellId;
    fb.blockData = cellData;
    fb.x = (double)bx + 0.5;
    fb.y = (double)by;
    fb.z = (double)bz + 0.5;
    fb.vx = fb.vy = fb.vz = 0.0;
    fb.lx = fb.x;
    fb.ly = fb.y;
    fb.lz = fb.z;
    fb.spawn_tick = cursestone::Server::getInstance().getCurrentTick();
    {
        std::lock_guard<std::mutex> lk(falling_blocks_mtx_);
        falling_blocks_[eid] = std::make_unique<FallingBlockEntity>(std::move(fb));
    }

    auto pk = std::make_shared<network::protocol::AddEntityPacket>();
    pk->eid = eid;
    pk->type = network::protocol::AddEntityPacket::TYPE_FALLING_BLOCK;
    pk->x = (float)(bx + 0.5);
    pk->y = (float)by;
    pk->z = (float)(bz + 0.5);
    pk->speedX = pk->speedY = pk->speedZ = 0.0f;
    pk->yaw = 0.0f;
    pk->pitch = 0.0f;
    network::protocol::SetEntityDataPacket::Entry meta;
    meta.index = network::protocol::SetEntityDataPacket::PROP_BLOCK_INFO;
    meta.type = network::protocol::SetEntityDataPacket::TYPE_INT;
    meta.ival = (int32_t)((uint32_t)cellId | ((uint32_t)cellData << 8));
    pk->metadata.push_back(meta);
    sendToChunkViewers(this, bx >> 4, bz >> 4, pk);

}

void World::dropItemAt(double x, double y, double z, uint16_t itemId, uint8_t count,
                       uint16_t damage) {
    if (itemId == 0 || count == 0)
        return;
    int64_t eid = cursestone::Server::getInstance().allocateEid();

    auto lcg = []() {
        return (double)std::rand() / (double)RAND_MAX;
    };

    auto pk = std::make_shared<network::protocol::AddItemEntityPacket>();
    pk->eid = eid;
    pk->itemId = (int16_t)itemId;
    pk->itemCount = count;
    pk->itemDamage = (int16_t)damage;
    pk->x = (float)x;
    pk->y = (float)y;
    pk->z = (float)z;
    pk->speedX = (float)(lcg() * 0.2 - 0.1);
    pk->speedY = 0.2f;
    pk->speedZ = (float)(lcg() * 0.2 - 0.1);
    sendToChunkViewers(this, (int32_t)std::floor(x) >> 4, (int32_t)std::floor(z) >> 4, pk);

    DroppedItem di;
    di.eid = eid;
    di.itemId = itemId;
    di.count = count;
    di.damage = damage;
    di.x = x;
    di.y = y;
    di.z = z;
    di.spawn_tick = cursestone::Server::getInstance().getCurrentTick();
    di.pickup_delay_ticks = 10; // World::dropItem() default (0.5 s)
    di.taken = false;
    di.vx = pk->speedX;
    di.vy = pk->speedY;
    di.vz = pk->speedZ;
    di.lx = x;
    di.ly = y;
    di.lz = z;
    {
        std::lock_guard<std::mutex> lk(dropped_items_mtx_);
        dropped_items_[eid] = std::make_unique<DroppedItem>(std::move(di));
    }
}

void World::tickFallingBlocks(uint64_t current_tick) {
    (void)current_tick; // age is per-record; no global tick dependency

    std::vector<FallingBlockEntity*> snapshot;
    {
        std::lock_guard<std::mutex> lk(falling_blocks_mtx_);
        snapshot.reserve(falling_blocks_.size());
        for (auto& [_, fb] : falling_blocks_) {
            if (fb && !fb->taken)
                snapshot.push_back(fb.get());
        }
    }
    if (snapshot.empty())
        return;
    std::sort(snapshot.begin(), snapshot.end(),
              [](const FallingBlockEntity* a, const FallingBlockEntity* b) {
                  if (a->y != b->y)
                      return a->y < b->y;
                  return a->eid < b->eid; // stable tie-break
              });

    for (FallingBlockEntity* fb : snapshot) {
        // --- Age + runaway cap (runs even for frozen entities) -------
        ++fb->age;
        if (fb->age > kFallingBlockMaxAge) {
            fb->taken = true;
            sendRemoveEntity(this, fb->eid);
            if (cursestone::Server::getInstance().debugMode()) {
                utils::MainLogger::get().info(
                    "[FALLING] eid=" + std::to_string(fb->eid) +
                    " despawned at age cap (chunk unloaded?) — block lost");
            }
            continue;
        }

        if (fb->y < 0.0 || fb->y > 256.0) {
            fb->taken = true;
            sendRemoveEntity(this, fb->eid);
            continue;
        }

        int fcx = (int)std::floor(fb->x) >> 4;
        int fcz = (int)std::floor(fb->z) >> 4;
        if (chunks_.getChunkIfLoaded(fcx, fcz) == nullptr)
            continue;

        // --- Gravity, then the swept move ( order) -----------
        fb->vy -= 0.04;

        mcp_aabb_t bb = mcp_aabb_make(fb->x - 0.49, fb->y, fb->z - 0.49, fb->x + 0.49, fb->y + 0.98,
                                      fb->z + 0.49);
        mcp_aabb_t lookup = mcp_aabb_clone_move(bb, fb->vx, fb->vy, fb->vz);
        const std::vector<physics::BlockBox> boxes = collisionBoxes(lookup);

        physics::MotionResult res = physics::sweep(bb, mcp_v3(fb->vx, fb->vy, fb->vz), boxes);
        fb->x += res.motion.x;
        fb->y += res.motion.y;
        fb->z += res.motion.z;

        if (res.motion.y < 0.0)
            fb->fall_distance += (float)(-res.motion.y);

        if (res.clipped_x)
            fb->vx = 0.0;
        if (res.clipped_z)
            fb->vz = 0.0;

        // --- Landing (: `if (onGround)`) ---------------
        if (res.on_ground) {
            fb->taken = true;

            int cx = (int)std::floor(fb->x);       // round(x - 0.5), x = cell + 0.5
            int cy = (int)std::floor(fb->y + 0.5); // round(y)
            int cz = (int)std::floor(fb->z);       // round(z - 0.5), z = cell + 0.5

            {
                auto mv = std::make_shared<network::protocol::MoveEntityPacket>();
                mv->eid = fb->eid;
                mv->x = (float)fb->x;
                mv->y = (float)fb->y;
                mv->z = (float)fb->z;
                sendToChunkViewers(this, cx >> 4, cz >> 4, mv);
            }
            sendRemoveEntity(this, fb->eid);

            // --- Convert back into a block ----------------------------
            // Vanilla FallingBlock landing rules: the body places itself
            // only into AIR (or over a snow layer, which it crushes);
            // any other occupied cell — a liquid pool included — kills
            // the body and spills the block as an item entity, which
            // burns away instantly in lava. The old shape treated a
            // liquid cell as placeable and REPLACED the puddle's water
            // or lava with the block, deleting a liquid source and
            // leaving a sand block floating inside the pool.
            bool chunkOk =
                (cy >= 0 && cy < 256) && (chunks_.getChunkIfLoaded(cx >> 4, cz >> 4) != nullptr);
            if (chunkOk) {
                uint8_t cellId = getBlockId(cx, cy, cz);
                if (cellId == block::AIR || cellId == block::SNOW_LAYER) {
                    setBlock(cx, cy, cz, fb->blockId, fb->blockData);
                    sendUpdateBlock(this, cx, cy, cz, fb->blockId, fb->blockData);
                    if (fb->blockId == block::ANVIL)
                        anvilLandingEffects(this, cx, cy, cz, fb->fall_distance);
                } else {
                    dropItemAt(fb->x, fb->y, fb->z, (uint16_t)fb->blockId, 1,
                               (uint16_t)fb->blockData);
                    if (fb->blockId == block::ANVIL)
                        anvilLandingEffects(this, cx, cy, cz, fb->fall_distance);
                }
            }
            continue;
        }

        // --- drag (: friction = 1 - drag = 0.98 on all axes) --
        fb->vx *= 0.98;
        fb->vy *= 0.98;
        fb->vz *= 0.98;

        double dx = fb->x - fb->lx, dy = fb->y - fb->ly, dz = fb->z - fb->lz;
        if (std::fabs(dx) < 0.0005 && std::fabs(dy) < 0.0005 && std::fabs(dz) < 0.0005)
            continue;
        fb->lx = fb->x;
        fb->ly = fb->y;
        fb->lz = fb->z;

        auto mv = std::make_shared<network::protocol::MoveEntityPacket>();
        mv->eid = fb->eid;
        mv->x = (float)fb->x;
        mv->y = (float)fb->y;
        mv->z = (float)fb->z;
        int32_t vcx = (int32_t)std::floor(fb->x) >> 4;
        int32_t vcz = (int32_t)std::floor(fb->z) >> 4;
        sendToChunkViewers(this, vcx, vcz, mv);
    }

    {
        std::lock_guard<std::mutex> lk(falling_blocks_mtx_);
        for (auto it = falling_blocks_.begin(); it != falling_blocks_.end();) {
            if (it->second && it->second->taken)
                it = falling_blocks_.erase(it);
            else
                ++it;
        }
    }
}

void World::primeTntBlock(int32_t x, int32_t y, int32_t z) {
    if (getBlockId(x, y, z) != block::TNT)
        return;
    setBlock(x, y, z, block::AIR, 0);
    broadcastBlockUpdate(x, y, z);
    // The reference toss: a small random horizontal drift plus the 0.2
    // vertical pop off the block.
    const double angle = ((double)std::rand() / ((double)RAND_MAX + 1.0) * 2.0 - 1.0) *
                         6.28318530717958647692;
    spawnPrimedTnt(x + 0.5, y, z + 0.5, 80, -std::sin(angle) * 0.02, 0.2,
                   -std::cos(angle) * 0.02);
    addSound(sound::TNTPrimeSound(Position((double)x + 0.5, (double)y, (double)z + 0.5)));
}

int World::createExplosion(double x, double y, double z, float power, bool breaksBlocks) {
    Explosion boom(world::Position(x, y, z, shared_from_this()), power, breaksBlocks);
    return boom.explode();
}

int64_t World::spawnPrimedTnt(double x, double y, double z, int fuseTicks, double vx,
                              double vy, double vz) {
    if (y < 0.0 || y > 255.0)
        return -1;
    {
        std::lock_guard<std::mutex> lk(mobs_mtx_);
        if (mobs_.size() >= cfg_.max_mobs)
            return -1;
    }
    const int64_t eid = cursestone::Server::getInstance().allocateEid();

    auto pk = std::make_shared<network::protocol::AddEntityPacket>();
    pk->eid = eid;
    pk->type = network::protocol::AddEntityPacket::TYPE_PRIMED_TNT;
    pk->x = (float)x;
    pk->y = (float)y;
    pk->z = (float)z;
    pk->speedX = (float)vx;
    pk->speedY = (float)vy;
    pk->speedZ = (float)vz;
    pk->yaw = 0.0f;
    pk->pitch = 0.0f;
    // The reference PrimedTNT spawn metadata: the ignited flag word plus
    // the fuse length property the client paces the flash animation from.
    {
        network::protocol::SetEntityDataPacket::Entry flags;
        flags.index = network::protocol::SetEntityDataPacket::PROP_FLAGS;
        flags.type = network::protocol::SetEntityDataPacket::TYPE_LONG;
        flags.ival = 1ll << network::protocol::SetEntityDataPacket::FLAG_BIT_IGNITED;
        pk->metadata.push_back(flags);
        network::protocol::SetEntityDataPacket::Entry fuse;
        fuse.index = network::protocol::SetEntityDataPacket::PROP_FUSE_LENGTH;
        fuse.type = network::protocol::SetEntityDataPacket::TYPE_INT;
        fuse.ival = fuseTicks;
        pk->metadata.push_back(fuse);
    }
    sendToChunkViewers(this, (int32_t)std::floor(x) >> 4, (int32_t)std::floor(z) >> 4, pk);

    auto body = std::make_unique<PrimedTntEntity>();
    body->eid = eid;
    body->x = x;
    body->y = y;
    body->z = z;
    body->vx = vx;
    body->vy = vy;
    body->vz = vz;
    body->lx = x;
    body->ly = y;
    body->lz = z;
    // The AddEntityPacket already carries the spawn motion, so the first
    // diff compares against it (not against zero).
    body->lmx = vx;
    body->lmy = vy;
    body->lmz = vz;
    body->fuse = fuseTicks;
    std::lock_guard<std::mutex> lk(primed_tnts_mtx_);
    primed_tnts_.emplace(eid, std::move(body));
    return eid;
}

void World::tickPrimedTnts(uint64_t) {
    std::vector<PrimedTntEntity*> snapshot;
    {
        std::lock_guard<std::mutex> lk(primed_tnts_mtx_);
        snapshot.reserve(primed_tnts_.size());
        for (auto& [_, t] : primed_tnts_) {
            if (t && !t->taken)
                snapshot.push_back(t.get());
        }
    }
    if (snapshot.empty())
        return;

    for (PrimedTntEntity* t : snapshot) {
        const int fcx = (int)std::floor(t->x) >> 4;
        const int fcz = (int)std::floor(t->z) >> 4;
        if (chunks_.getChunkIfLoaded(fcx, fcz) == nullptr)
            continue; // Frozen while the chunk is away (the falling-block rule).

        // The reference fuse cadence: the fuse property rides the wire
        // every 5th tick; the client paces the white flash from it.
        if (t->fuse % 5 == 0) {
            auto fd = std::make_shared<network::protocol::SetEntityDataPacket>();
            fd->eid = t->eid;
            network::protocol::SetEntityDataPacket::Entry fuse;
            fuse.index = network::protocol::SetEntityDataPacket::PROP_FUSE_LENGTH;
            fuse.type = network::protocol::SetEntityDataPacket::TYPE_INT;
            fuse.ival = t->fuse;
            fd->entries.push_back(fuse);
            sendToChunkViewers(this, fcx, fcz, fd);
        }

        // Detonation: the body leaves the wire and the power-4 blast runs
        // from the body's mid-height, exactly like the reference
        // PrimedTNT (height 0.98, so the source sits half a body up).
        if (--t->fuse <= 0) {
            t->taken = true;
            sendRemoveEntity(this, t->eid);
            world::Explosion boom(
                world::Position(t->x, t->y + 0.49, t->z, shared_from_this()), 4.0f);
            boom.explode();
            continue;
        }

        // Physics of the reference PrimedTNT: gravity 0.04, drag 0.02,
        // ground bounce -0.5 vertical and 0.7 horizontal.
        t->vy -= 0.04;

        mcp_aabb_t bb = mcp_aabb_make(t->x - 0.49, t->y, t->z - 0.49, t->x + 0.49,
                                      t->y + 0.98, t->z + 0.49);
        mcp_aabb_t lookup = mcp_aabb_clone_move(bb, t->vx, t->vy, t->vz);
        const std::vector<physics::BlockBox> boxes = collisionBoxes(lookup);

        physics::MotionResult res = physics::sweep(bb, mcp_v3(t->vx, t->vy, t->vz), boxes);
        t->x += res.motion.x;
        t->y += res.motion.y;
        t->z += res.motion.z;

        if (res.clipped_x)
            t->vx = 0.0;
        if (res.clipped_z)
            t->vz = 0.0;

        t->vx *= 0.98;
        t->vy *= 0.98;
        t->vz *= 0.98;
        if (res.on_ground) {
            t->vy *= -0.5;
            t->vx *= 0.7;
            t->vz *= 0.7;
        }

        // The reference Entity::updateMovement cadence: the clients
        // dead-reckon the body from the last SetEntityMotionPacket and run
        // no collision of their own, so the motion rides the wire whenever
        // it drifted past 0.05 and the absolute position corrects that dead
        // reckoning every tick it drifted past 0.01 blocks. On the landing
        // tick the client copy still integrates the last fall motion and
        // sinks under the surface — with a looser position threshold the
        // correction never comes (the resting body stops drifting) and the
        // primed body stays buried until detonation.
        const double dx = t->x - t->lx, dy = t->y - t->ly, dz = t->z - t->lz;
        const bool moved = dx * dx + dy * dy + dz * dz > 0.0001; // 0.01^2.

        const double mdx = t->vx - t->lmx, mdy = t->vy - t->lmy, mdz = t->vz - t->lmz;
        const double diff_motion = mdx * mdx + mdy * mdy + mdz * mdz;
        const double motion_sq = t->vx * t->vx + t->vy * t->vy + t->vz * t->vz;
        const bool motion_changed =
            diff_motion > 0.0025 || // 0.05^2.
            (diff_motion > 0.0001 && motion_sq <= 0.0001);

        if (moved) {
            t->lx = t->x;
            t->ly = t->y;
            t->lz = t->z;
            auto mv = std::make_shared<network::protocol::MoveEntityPacket>();
            mv->eid = t->eid;
            mv->x = (float)t->x;
            mv->y = (float)t->y;
            mv->z = (float)t->z;
            mv->onGround = res.on_ground;
            sendToChunkViewers(this, (int32_t)std::floor(t->x) >> 4,
                               (int32_t)std::floor(t->z) >> 4, mv);
        }
        if (motion_changed) {
            t->lmx = t->vx;
            t->lmy = t->vy;
            t->lmz = t->vz;
            auto mt = std::make_shared<network::protocol::SetEntityMotionPacket>();
            mt->entities.push_back({t->eid, (float)t->vx, (float)t->vy, (float)t->vz});
            sendToChunkViewers(this, (int32_t)std::floor(t->x) >> 4,
                               (int32_t)std::floor(t->z) >> 4, mt);
        }
    }

    {
        std::lock_guard<std::mutex> lk(primed_tnts_mtx_);
        for (auto it = primed_tnts_.begin(); it != primed_tnts_.end();) {
            if (it->second && it->second->taken)
                it = primed_tnts_.erase(it);
            else
                ++it;
        }
    }
}

void World::blastPushRecords(double x, double y, double z, double blast_size) {
    if (blast_size <= 0.0)
        return;
    // The reference setMotion shove: each record's motion is overwritten
    // with the (source -> record) direction scaled by the impact share, so
    // the blast throws items, falling blocks and other primed bodies away
    // from the crater. No packets here: the item, falling-block and TNT
    // passes broadcast the changed motion on their own cadence.
    const auto shove = [x, y, z, blast_size](double ex, double ey, double ez, double& vx,
                                             double& vy, double& vz) {
        const double dx = ex - x, dy = ey - y, dz = ez - z;
        const double distance = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (distance > blast_size)
            return;
        const double impact = 1.0 - distance / blast_size;
        const double len = distance > 1e-6 ? distance : 1.0;
        vx = dx / len * impact;
        vy = dy / len * impact;
        vz = dz / len * impact;
    };
    {
        std::lock_guard<std::mutex> lk(dropped_items_mtx_);
        for (auto& [_, di] : dropped_items_) {
            if (!di || di->taken)
                continue;
            shove(di->x, di->y, di->z, di->vx, di->vy, di->vz);
        }
    }
    {
        std::lock_guard<std::mutex> lk(falling_blocks_mtx_);
        for (auto& [_, fb] : falling_blocks_) {
            if (!fb || fb->taken)
                continue;
            shove(fb->x, fb->y, fb->z, fb->vx, fb->vy, fb->vz);
        }
    }
    {
        std::lock_guard<std::mutex> lk(primed_tnts_mtx_);
        for (auto& [_, t] : primed_tnts_) {
            if (!t || t->taken)
                continue;
            shove(t->x, t->y, t->z, t->vx, t->vy, t->vz);
        }
    }
}

size_t World::tickTiles(uint64_t current_tick) {
    std::vector<std::shared_ptr<cursestone::tile::Tile>> snapshot;
    {
        std::lock_guard<std::mutex> lk(tiles_mtx_);
        snapshot.reserve(tiles_.size());
        for (auto& [_, t] : tiles_)
            snapshot.push_back(t);
    }
    size_t n = 0;
    for (auto& t : snapshot) {
        if (!t)
            continue;
        t->tick(current_tick);
        ++n;
    }
    return n;
}

void World::registerLoader(uint64_t id, class ChunkLoader* loader) {
    loaders_[id] = loader;
}

void World::unregisterLoader(uint64_t id) {
    loaders_.erase(id);
}

DroppedItem* World::droppedItem(int64_t eid) {
    std::lock_guard<std::mutex> lk(dropped_items_mtx_);
    auto it = dropped_items_.find(eid);
    if (it == dropped_items_.end())
        return nullptr;
    return it->second.get();
}

std::vector<DroppedItem*> World::droppedItems() {
    std::lock_guard<std::mutex> lk(dropped_items_mtx_);
    std::vector<DroppedItem*> out;
    out.reserve(dropped_items_.size());
    for (auto& [_, di] : dropped_items_) {
        if (di && !di->taken)
            out.push_back(di.get());
    }
    return out;
}

void World::addDroppedItem(const DroppedItem& di) {
    std::lock_guard<std::mutex> lk(dropped_items_mtx_);
    auto copy = std::make_unique<DroppedItem>(di);
    dropped_items_[di.eid] = std::move(copy);
}

void World::removeDroppedItem(int64_t eid) {
    std::lock_guard<std::mutex> lk(dropped_items_mtx_);
    auto it = dropped_items_.find(eid);
    if (it != dropped_items_.end()) {
        it->second->taken = true;
    }
}

bool World::tryClaimDroppedItem(int64_t eid) {
    std::lock_guard<std::mutex> lk(dropped_items_mtx_);
    auto it = dropped_items_.find(eid);
    if (it == dropped_items_.end())
        return false;
    DroppedItem* di = it->second.get();
    if (!di || di->taken)
        return false;
    di->taken = true;
    return true;
}

std::shared_ptr<cursestone::tile::Tile> World::getTile(int32_t x, int32_t y, int32_t z) {
    ensureTilesLoaded(x >> 4, z >> 4);
    std::lock_guard<std::mutex> lk(tiles_mtx_);
    auto it = tiles_.find(packTilePos(x, y, z));
    if (it == tiles_.end())
        return nullptr;
    return it->second;
}

void World::setTile(int32_t x, int32_t y, int32_t z, std::shared_ptr<cursestone::tile::Tile> t) {
    const uint64_t tkey = packTilePos(x, y, z);
    const uint64_t ckey = packChunkPos(x >> 4, z >> 4);
    std::lock_guard<std::mutex> lk(tiles_mtx_);
    // try_emplace never consumes its argument when the key already exists,
    // so an overwrite at an occupied position updates the registry entry
    // and its per-chunk slot in one pass instead of leaving the previous
    // tile behind in the index.
    auto [it, inserted] = tiles_.try_emplace(tkey, std::move(t));
    if (!inserted)
        it->second = std::move(t);
    auto& bucket = tiles_by_chunk_[ckey];
    for (auto& slot : bucket) {
        if (slot.key == tkey) {
            slot.tile = it->second;
            return;
        }
    }
    bucket.push_back(TileSlot{tkey, it->second});
}

void World::applyTileBlob(const uint8_t* data, size_t len) {
    if (!data || len == 0)
        return;
    utils::TagGuard tag(cursestone::nbt::read(data, len, /*little_endian=*/true));
    if (!tag)
        return;
    const char* id = cursestone::nbt::get_string(tag.get(), "id", "");
    const int32_t tx = cursestone::nbt::get_int(tag.get(), "x", 0);
    const int32_t ty = cursestone::nbt::get_int(tag.get(), "y", 0);
    const int32_t tz = cursestone::nbt::get_int(tag.get(), "z", 0);

    // Same id -> tile mapping the chunk-blob hydration uses.
    std::shared_ptr<cursestone::tile::Tile> tile;
    cursestone::world::Position pos(tx, ty, tz);
    if (std::strcmp(id, "Chest") == 0) {
        tile = std::make_shared<cursestone::tile::TileChest>(pos);
    } else if (std::strcmp(id, "Sign") == 0) {
        tile = std::make_shared<cursestone::tile::TileSign>(pos);
    } else if (std::strcmp(id, "Furnace") == 0) {
        tile = std::make_shared<cursestone::tile::TileFurnace>(pos);
    }
    if (!tile)
        return;
    tile->readNBT(tag.get());

    const uint64_t tkey = packTilePos(tx, ty, tz);
    const uint64_t tileCk =
        packChunkPos(static_cast<int32_t>(tx) >> 4, static_cast<int32_t>(tz) >> 4);
    std::lock_guard<std::mutex> lk(tiles_mtx_);
    // Insert-only, hydration rules: a tile already at that position — a
    // player-placed one, or one a concurrent hydration just created from
    // this same blob — is newer than what we hold, so the blob loses.
    auto [it, inserted] = tiles_.try_emplace(tkey, std::move(tile));
    if (inserted) {
        tiles_by_chunk_[tileCk].push_back(TileSlot{tkey, it->second});
    }
}

void World::removeTile(int32_t x, int32_t y, int32_t z) {
    const uint64_t tkey = packTilePos(x, y, z);
    const uint64_t ckey = packChunkPos(x >> 4, z >> 4);
    std::lock_guard<std::mutex> lk(tiles_mtx_);
    if (tiles_.erase(tkey) == 0)
        return;
    tiles_dirty_chunks_.insert(ckey);
    auto bit = tiles_by_chunk_.find(ckey);
    if (bit == tiles_by_chunk_.end())
        return;
    auto& bucket = bit->second;
    for (size_t i = 0; i < bucket.size(); ++i) {
        if (bucket[i].key == tkey) {
            bucket[i] = std::move(bucket.back());
            bucket.pop_back();
            break;
        }
    }
    if (bucket.empty())
        tiles_by_chunk_.erase(bit); // No bucket for tile-less chunks.
}

void World::dropResidentTileBlob(int32_t x, int32_t y, int32_t z) {
    if (y < 0 || y > 255)
        return;
    mcp_chunk_t* c = chunks_.getChunkIfLoaded(x >> 4, z >> 4);
    if (!c)
        return;
    // The live chunk's blob list is tick-thread state (the generation
    // workers never touch a resident chunk's tile_entities), so this
    // walk needs no lock — see the header comment.
    for (size_t i = 0; i < c->tile_entity_count; ++i) {
        const uint8_t* blob = c->tile_entities[i];
        const size_t blen = c->tile_entity_lens ? c->tile_entity_lens[i] : 0;
        std::string tileId;
        int32_t bx = 0, by = 0, bz = 0;
        if (cursestone::tile::parseTileBlobHeader(blob, blen, tileId, bx, by, bz) &&
            bx == x && by == y && bz == z) {
            mcp_chunk_remove_tile_entity_at(c, i);
            c->dirty = true; // the save loses the blob with the tile
            break;
        }
    }
}

std::vector<std::shared_ptr<cursestone::tile::Tile>> World::getTilesInChunk(int32_t cx,
                                                                            int32_t cz) {
    // notifyViewers=false: both callers of this helper (the chunk-stream
    // tile pass and the post-spawn resync) deliver the returned tiles
    // themselves — a broadcast here would double-send.
    ensureTilesLoaded(cx, cz, /*notifyViewers=*/false);
    std::vector<std::shared_ptr<cursestone::tile::Tile>> out;
    std::lock_guard<std::mutex> lk(tiles_mtx_);
    // The per-chunk index hands over this chunk's tiles directly;
    // scanning every tile entity in the world per streamed chunk would
    // be O(all tiles) per chunk stream.
    auto bit = tiles_by_chunk_.find(packChunkPos(cx, cz));
    if (bit == tiles_by_chunk_.end())
        return out;
    out.reserve(bit->second.size());
    for (auto& slot : bit->second) {
        if (slot.tile)
            out.push_back(slot.tile);
    }
    return out;
}

void World::ensureTilesLoaded(int32_t cx, int32_t cz, bool notifyViewers) {
    uint64_t ckey = packChunkPos(cx, cz);
    mcp_chunk_t* c = chunks_.getChunkIfLoaded(cx, cz);
    if (!c)
        return;

    // Tiles born in this pass. Announced to the chunk's viewers after the
    // pass completes: a tile registered while nobody holds the chunk (a
    // generation-time hydration, a save pass on an idle world) announces
    // nothing — spawnTileToViewers finds no recipients and returns.
    std::vector<std::shared_ptr<cursestone::tile::Tile>> freshTiles;

    // PERF (per-stream re-scan): the serial gate. `sendChunkTiles` runs
    // on every chunk stream; without a gate it would force a full
    // invalidate, so the block scan below would walk all 32768 cells of
    // every streamed chunk even when nothing had changed since the last
    // pass. The chunk carries a block-edit serial; re-scan only when it
    // moved (or the chunk was never hydrated this session). The serial
    // read races with worker-side spill writes by design: it is captured
    // BEFORE the scan and stored back as-is, so an edit that lands
    // mid-scan leaves a stale (lower) serial behind and the next call
    // re-scans — conservative, never a missed tile.
    const uint32_t serial = c->block_edit_serial;
    {
        std::lock_guard<std::mutex> lk(tiles_mtx_);
        auto it = tiles_hydrated_serial_.find(ckey);
        if (tiles_hydrated_chunks_.count(ckey) && it != tiles_hydrated_serial_.end() &&
            it->second == serial)
            return; // Nothing new since the last scan: zero work.
        if (!tiles_hydrated_chunks_.count(ckey)) {
            // Claim the blob phase before parsing: another thread may
            // reach this chunk concurrently.
            tiles_hydrated_chunks_.insert(ckey);
        }
    }

    if (c->tile_entities && c->tile_entity_count > 0) {
        for (size_t i = 0; i < c->tile_entity_count; ++i) {
            const uint8_t* blob = c->tile_entities[i];
            size_t blen = c->tile_entity_lens ? c->tile_entity_lens[i] : 0;
            if (!blob || blen == 0)
                continue;
            utils::TagGuard tag(cursestone::nbt::read(blob, blen, /*little_endian=*/true));
            if (!tag)
                continue;

            const char* id = cursestone::nbt::get_string(tag.get(), "id", "");
            int32_t tx = cursestone::nbt::get_int(tag.get(), "x", 0);
            int32_t ty = cursestone::nbt::get_int(tag.get(), "y", 0);
            int32_t tz = cursestone::nbt::get_int(tag.get(), "z", 0);

            // A live tile at the blob's position outranks the stored
            // compound: the registry instance holds the current state and
            // the blob only what the last save pass saw. That save pass
            // rebuilds tile_entities AFTER its own hydration scan (the
            // serial claim above predates the rebuild), so its scratch
            // blob lingers in the resident chunk — and a live edit that
            // touches the same cell (the chest break handler writes air,
            // then probes getTile) makes this re-scan read blob + missing
            // block as legacy damage and heal the broken chest back over
            // the player's edit. The next block scan would then re-create
            // the tile the blob describes and the next save would persist
            // it — the chest regenerates on every break-save cycle. The
            // try_emplace below already refuses to clobber a live tile;
            // the heal ahead of it needed the same rule.
            {
                std::lock_guard<std::mutex> lk(tiles_mtx_);
                if (tiles_.count(packTilePos(tx, ty, tz)) != 0)
                    continue;
            }

            std::shared_ptr<cursestone::tile::Tile> tile;
            cursestone::world::Position pos(tx, ty, tz);
            if (std::strcmp(id, "Chest") == 0) {
                tile = std::make_shared<cursestone::tile::TileChest>(pos);
            } else if (std::strcmp(id, "Sign") == 0) {
                tile = std::make_shared<cursestone::tile::TileSign>(pos);
            } else if (std::strcmp(id, "Furnace") == 0) {
                tile = std::make_shared<cursestone::tile::TileFurnace>(pos);
            }
            if (tile) {
                // Block↔tile invariant at the hydration seam. The tile
                // blob is the client's block actor (the 0.15 chest model
                // is drawn by the actor, which only binds over a matching
                // block), so a blob whose block went missing heals its
                // block back before the tile materializes — that is the
                // repair path for worlds saved by builds whose
                // generation-time writes could stomp a chest block while
                // its tile survived. A blob over a DIFFERENT block-entity
                // block is a real conflict and stays unhydrated.
                const uint8_t expected = cursestone::tile::blockIdForTileId(id);
                const bool inBounds = ty >= 0 && ty < 128;
                if (expected != 0 && inBounds) {
                    const uint8_t at =
                        mcp_chunk_get_block_id(c, tx & 15, ty, tz & 15);
                    if (at != expected && !cursestone::tile::isTileBlock(at)) {
                        uint8_t data = 0;
                        if (expected == (uint8_t)block::CHEST) {
                            int32_t facing =
                                cursestone::nbt::get_int(tag.get(), "facing", 2);
                            data = (uint8_t)(facing >= 2 && facing <= 5 ? facing : 2);
                        }
                        mcp_chunk_set_block_full(c, tx & 15, ty, tz & 15, expected, data);
                        mcp_chunk_recalculate_height_map(c);
                        c->dirty = true; // the healed pair persists too
                        // The client's own block grid must carry the healed
                        // block too: the actor only binds over a matching
                        // block, and a legacy-save world streamed before
                        // this heal left the chest cell empty client-side.
                        broadcastBlockUpdate(tx, ty, tz);
                        utils::MainLogger::get().debug(
                            "Tile-block heal: restored " + std::to_string(expected) + " under '" +
                            id + "' at " + std::to_string(tx) + ", " + std::to_string(ty) + ", " +
                            std::to_string(tz));
                    }
                }
                tile->readNBT(tag.get());
                const uint64_t tkey = packTilePos(tx, ty, tz);
                // Bucket by the tile's OWN claimed chunk, not the chunk the
                // blob was read from: syncTilesToChunks and getTilesInChunk
                // key on tile positions, so a hand-edited blob pointing
                // outside its chunk lands where the rest of the engine
                // expects it (same grouping the world map scan used).
                const uint64_t tileCk =
                    packChunkPos(static_cast<int32_t>(tx) >> 4, static_cast<int32_t>(tz) >> 4);
                std::lock_guard<std::mutex> lk(tiles_mtx_);
                // Re-hydration (a chunk streamed again after the client
                // dropped it) must never clobber a LIVE tile with the
                // stored blob — the in-memory instance holds the current
                // state, the blob only what the last sync saw. try_emplace
                // encodes that rule: an occupied position keeps its live
                // instance and the blob's tile is discarded.
                auto [it, inserted] = tiles_.try_emplace(tkey, std::move(tile));
                if (inserted) {
                    tiles_by_chunk_[tileCk].push_back(TileSlot{tkey, it->second});
                    freshTiles.push_back(it->second);
                }
            }
        }
    }

    hydrateTilesFromBlocks(cx, cz, c, &freshTiles);

    // Record the PRE-scan serial (not a re-read): an edit that landed
    // while this thread was scanning bumped the chunk's serial past
    // `serial`, and storing the re-read value would mark the edit as
    // already seen — exactly the missed-tile bug this gate prevents.
    // Storing the pre-scan value makes that edit re-scan next call.
    {
        std::lock_guard<std::mutex> lk(tiles_mtx_);
        tiles_hydrated_serial_[ckey] = serial;
    }

    // Announce what this pass created. The chunk-stream tile pass passes
    // notifyViewers=false (its caller sends the same tiles); every other
    // entry (getTile probe, save pass, post-load access) births tiles
    // outside any stream, and without this the tile would stay silent
    // until a re-stream that a normal 0.15 session never produces.
    if (notifyViewers && !freshTiles.empty()) {
        for (auto& t : freshTiles)
            spawnTileToViewers(*t);
    }
}

void World::invalidateTileHydration(int32_t cx, int32_t cz) {
    std::lock_guard<std::mutex> lk(tiles_mtx_);
    const uint64_t ckey = packChunkPos(cx, cz);
    tiles_hydrated_chunks_.erase(ckey);
    tiles_hydrated_serial_.erase(ckey); // Force a fresh block scan too.
}

void World::hydrateTilesFromBlocks(int32_t cx, int32_t cz, mcp_chunk_t* c,
                                   std::vector<std::shared_ptr<cursestone::tile::Tile>>* freshOut) {
    using cursestone::tile::createTileForBlock;
    using cursestone::tile::isTileBlock;

    const int32_t baseX = cx * 16, baseZ = cz * 16;
    std::vector<std::shared_ptr<cursestone::tile::Tile>> fresh;
    for (int32_t y = 0; y < 128; ++y)
        for (int32_t lz = 0; lz < 16; ++lz)
            for (int32_t lx = 0; lx < 16; ++lx) {
                const uint8_t id = mcp_chunk_get_block_id(c, lx, y, lz);
                if (!isTileBlock(id))
                    continue;
                const int32_t wx = baseX + lx, wz = baseZ + lz;
                {
                    std::lock_guard<std::mutex> lk(tiles_mtx_);
                    if (tiles_.count(packTilePos(wx, y, wz)))
                        continue;
                }
                fresh.push_back(createTileForBlock(
                    id, cursestone::world::Position((double)wx, (double)y, (double)wz)));
            }
    if (fresh.empty())
        return;

    const uint64_t ckey = packChunkPos(cx, cz);
    std::lock_guard<std::mutex> lk(tiles_mtx_);
    // emplace, not overwrite: a tile that raced in between the per-cell
    // check above and this batch wins, matching the blob-path rule that a
    // live instance is never clobbered by a re-hydration pass.
    for (auto& t : fresh) {
        if (!t)
            continue;
        const uint64_t tkey = packTilePos((int32_t)t->position().x, (int32_t)t->position().y,
                                          (int32_t)t->position().z);
        auto [it, inserted] = tiles_.try_emplace(tkey, std::move(t));
        if (inserted) {
            tiles_by_chunk_[ckey].push_back(TileSlot{tkey, it->second});
            if (freshOut)
                freshOut->push_back(it->second);
        }
    }
}

void World::syncTilesToChunks() {
    std::unordered_map<uint64_t, std::vector<std::shared_ptr<cursestone::tile::Tile>>> byChunk;
    bool anyDirty = false;
    std::vector<uint64_t> emptiedChunks;
    {
        std::lock_guard<std::mutex> lk(tiles_mtx_);
        // Group tiles by owning chunk straight from the per-chunk index;
        // only chunks that actually carry dirty tiles pay for a copy.
        // Rebuilding the whole grouping out of the world map on every
        // save pass would be O(all tiles) regardless of dirtiness.
        for (auto& [ckey, bucket] : tiles_by_chunk_) {
            bool chunkHasDirty = false;
            for (auto& slot : bucket) {
                if (slot.tile && slot.tile->isDirty()) {
                    chunkHasDirty = true;
                    break;
                }
            }
            if (!chunkHasDirty)
                continue;
            anyDirty = true;
            auto& out = byChunk[ckey];
            out.reserve(bucket.size());
            for (auto& slot : bucket)
                if (slot.tile)
                    out.push_back(slot.tile);
        }
        for (uint64_t ck : tiles_dirty_chunks_) {
            if (byChunk.find(ck) == byChunk.end())
                byChunk[ck] = {};
        }
        anyDirty = anyDirty || !tiles_dirty_chunks_.empty();
    }
    if (!anyDirty)
        return; // Nothing changed since the last save.

    for (auto& [ckey, tilesInChunk] : byChunk) {
        bool chunkHasDirty = false;
        for (auto& t : tilesInChunk)
            if (t->isDirty()) {
                chunkHasDirty = true;
                break;
            }
        bool emptied = false;
        {
            std::lock_guard<std::mutex> lk(tiles_mtx_);
            emptied = tiles_dirty_chunks_.count(ckey) != 0;
        }
        if (!chunkHasDirty && !emptied)
            continue;

        int32_t cx = static_cast<int32_t>(ckey >> 32);
        int32_t cz = static_cast<int32_t>(ckey & 0xFFFFFFFFULL);
        mcp_chunk_t* c = chunks_.getChunkIfLoaded(cx, cz);
        if (!c)
            continue; // Chunk unloaded; retry on the next save.

        // Hydrate BEFORE the rebuild: a freshly generated chunk can carry
        // generation-time tile blobs (structure chests) the registry has
        // not absorbed yet — rebuilding tile_entities from the registry
        // now would wipe them before the first hydration ever read them.
        // ensureTilesLoaded is a no-op for chunks that already hydrated.
        ensureTilesLoaded(cx, cz);

        mcp_chunk_clear_tile_entities(c);
        for (auto& t : tilesInChunk) {
            utils::TagGuard tag(new cursestone::nbt::CompoundTag());
            if (!tag)
                continue;
            t->writeNBT(tag.get());
            std::vector<uint8_t> bbuf;
            cursestone::nbt::write(tag.get(), /*little_endian=*/true, bbuf);
            if (!bbuf.empty()) {
                mcp_chunk_add_tile_entity(c, bbuf.data(), bbuf.size());
                t->clearDirty(); // Clear only after writing to the chunk.
            }
        }
        c->dirty = true; // Ensure flushDirty() saves this chunk.
        if (emptied) {
            std::lock_guard<std::mutex> lk(tiles_mtx_);
            tiles_dirty_chunks_.erase(ckey);
        }
    }
}

void World::evictTilesForChunk(int32_t cx, int32_t cz) {
    uint64_t ckey = packChunkPos(cx, cz);

    std::vector<std::shared_ptr<cursestone::tile::Tile>> tilesInChunk;
    {
        std::lock_guard<std::mutex> lk(tiles_mtx_);
        // The per-chunk bucket enumerates exactly this chunk's tiles, and
        // each slot carries its packed key — the registry erases by key
        // instead of scanning (and re-deriving chunk coordinates from
        // float positions of) every tile in the world.
        auto bit = tiles_by_chunk_.find(ckey);
        if (bit != tiles_by_chunk_.end()) {
            for (auto& slot : bit->second) {
                tiles_.erase(slot.key);
                if (slot.tile)
                    tilesInChunk.push_back(std::move(slot.tile));
            }
            tiles_by_chunk_.erase(bit);
        }
        tiles_hydrated_chunks_.erase(ckey); // Rehydrate on the next load.
        tiles_hydrated_serial_.erase(ckey);
    }
    if (tilesInChunk.empty())
        return;

    bool anyDirty = false;
    for (auto& t : tilesInChunk)
        if (t->isDirty()) {
            anyDirty = true;
            break;
        }
    if (!anyDirty)
        return; // Nothing to flush.

    mcp_chunk_t* c = chunks_.getChunkIfLoaded(cx, cz);
    if (!c)
        return; // Chunk is gone; unsaved tile data is lost.

    mcp_chunk_clear_tile_entities(c);
    for (auto& t : tilesInChunk) {
        utils::TagGuard tag(new cursestone::nbt::CompoundTag());
        if (!tag)
            continue;
        t->writeNBT(tag.get());
        std::vector<uint8_t> bbuf;
        cursestone::nbt::write(tag.get(), /*little_endian=*/true, bbuf);
        if (!bbuf.empty()) {
            mcp_chunk_add_tile_entity(c, bbuf.data(), bbuf.size());
        }
    }
    c->dirty = true; // Ensure ChunkManager saves this chunk.
}

// The spawn protection window: the spawn chunk plus one chunk in every
// direction — the square the reference keeps permanently loaded so a
// world always streams its spawn point.
bool World::isSpawnChunk(int32_t cx, int32_t cz) const {
    const int32_t scx = (int32_t)std::floor(spawn_.x) >> 4;
    const int32_t scz = (int32_t)std::floor(spawn_.z) >> 4;
    return std::abs(cx - scx) <= 1 && std::abs(cz - scz) <= 1;
}

int World::unloadDistantChunks(const std::vector<ChunkViewer>& viewers, int32_t margin,
                               size_t max_chunks) {
    const auto now = std::chrono::steady_clock::now();
    auto covered = [&viewers, margin, this](int32_t cx, int32_t cz) {
        for (auto& v : viewers) {
            if (v.world && v.world != this)
                continue; // a viewer of another world protects nothing here
            const int32_t dist = std::max(std::abs(cx - v.cx), std::abs(cz - v.cz));
            if (dist <= v.view_radius + margin)
                return true;
        }
        return false;
    };
    auto packed = [](int32_t cx, int32_t cz) {
        return ((uint64_t)(uint32_t)cx << 32) | (uint64_t)(uint32_t)cz;
    };

    // Queue pass: a loaded chunk no viewer covers joins the queue once
    // (the queued moment is the first uncovered pass; the entry is never
    // refreshed while it stays queued) and spawn chunks never queue.
    for (auto& [cx, cz] : chunks_.loadedChunkCoords()) {
        if (covered(cx, cz) || isSpawnChunk(cx, cz))
            continue;
        chunk_unload_queue_.emplace(packed(cx, cz), now);
    }

    // Drain pass: entries past the 10-second stay unload here, bounded by
    // the chunk count AND a wall-time budget (a sweep that saves dirty
    // chunks inline pays real I/O per chunk; the time cap keeps the worst
    // sweep inside one tick's budget). A chunk a viewer covers again and
    // a chunk whose unload event cancels both stay queued.
    int unloaded = 0;
    const auto sweep_deadline = now + std::chrono::milliseconds(50);
    for (auto it = chunk_unload_queue_.begin(); it != chunk_unload_queue_.end();) {
        if (max_chunks != 0 && (size_t)unloaded >= max_chunks)
            break;
        if (std::chrono::steady_clock::now() >= sweep_deadline)
            break;
        if (now - it->second < std::chrono::seconds(10)) {
            ++it;
            continue;
        }
        const int32_t cx = (int32_t)(uint32_t)(it->first >> 32);
        const int32_t cz = (int32_t)(uint32_t)(it->first & 0xFFFFFFFFu);
        if (chunks_.getChunkIfLoaded(cx, cz) == nullptr) {
            // Gone through another path (world save, forced flush); the
            // entry has nothing left to unload.
            it = chunk_unload_queue_.erase(it);
            continue;
        }
        if (covered(cx, cz)) {
            ++it;
            continue;
        }

        // Cancellable eviction (F4): cancelling keeps the chunk
        // resident this sweep; nothing was flushed yet.
        {
            event::world::ChunkUnloadEvent uev(this, cx, cz);
            event::EventManager::get().call(uev);
            if (uev.isCancelled()) {
                ++it;
                continue;
            }
        }
        evictTilesForChunk(cx, cz); // Flush and remove tiles before unloading the chunk.
        evictMobsForChunk(cx, cz);  // Flush mob bodies into the chunk, then drop the records.
        if (chunks_.unloadChunk(cx, cz, /*save=*/true)) {
            it = chunk_unload_queue_.erase(it);
            ++unloaded;
        } else {
            ++it;
        }
    }
    return unloaded;
}

// despawnEntitiesFor — the same-dimension world-switch goodbye sweep.
// The 0.15.10 client only drops its entity map on a ChangeDimensionPacket.
// A switch between two worlds in the SAME dimension (plugin worlds are all
// dimension 0) leaves every mob, item drop, arrow, falling block and
// floating-text carrier of the old world rendered on top of the new
// terrain. This sweep removes them for one viewer; the destination world's
// chunk stream re-adds its own entities, and the player's known-mob set is
// cleared so returning re-sends everything.
void World::despawnEntitiesFor(Player* viewer) {
    if (!viewer || !viewer->spawned() || viewer->isPendingRemoval())
        return;

    std::vector<int64_t> eids;
    {
        std::lock_guard<std::mutex> lk(mobs_mtx_);
        eids.reserve(mobs_.size());
        for (const auto& [id, m] : mobs_) {
            if (m)
                eids.push_back(id);
        }
    }
    {
        std::lock_guard<std::mutex> lk(dropped_items_mtx_);
        for (const auto& [id, di] : dropped_items_) {
            if (di && !di->taken)
                eids.push_back(id);
        }
    }
    {
        std::lock_guard<std::mutex> lk(arrows_mtx_);
        for (const auto& [id, a] : arrows_) {
            if (a && !a->taken)
                eids.push_back(id);
        }
    }
    {
        std::lock_guard<std::mutex> lk(falling_blocks_mtx_);
        for (const auto& [id, fb] : falling_blocks_) {
            if (fb && !fb->taken)
                eids.push_back(id);
        }
    }

    // One RemoveEntityPacket per eid (the wire carries a single id each);
    // sendPacket runs without any world lock held. Clients ignore ids they
    // never held, so this is safe for viewers that saw only part of the set.
    for (int64_t eid : eids) {
        auto rm = std::make_shared<network::protocol::RemoveEntityPacket>();
        rm->eid = eid;
        viewer->sendPacket(rm);
        viewer->forgetMob(eid);
    }

    // Floating-text carriers: despawnFrom is idempotent and keeps the
    // per-text viewer set honest (the 1 Hz viewer sync would also retire
    // this viewer, but a full second of a ghost tag in the new world is
    // noticeable — remove it now).
    std::vector<particle::FloatingTextParticle*> texts;
    {
        std::lock_guard<std::mutex> lk(floating_texts_mtx_);
        texts.reserve(floating_texts_.size());
        for (const auto& [id, t] : floating_texts_) {
            if (t)
                texts.push_back(t.get());
        }
    }
    for (particle::FloatingTextParticle* t : texts)
        t->despawnFrom(*viewer);
}

void World::sendWeatherTo(Player* p) {
    if (!p)
        return;
    auto stop_rain = std::make_shared<network::protocol::LevelEventPacket>();
    stop_rain->evid = network::protocol::LevelEventPacket::EVENT_STOP_RAIN;
    stop_rain->data = (int32_t)rain_strength_;
    p->sendPacket(stop_rain);

    auto stop_thunder = std::make_shared<network::protocol::LevelEventPacket>();
    stop_thunder->evid = network::protocol::LevelEventPacket::EVENT_STOP_THUNDER;
    stop_thunder->data = (int32_t)thunder_strength_;
    p->sendPacket(stop_thunder);

    if (isRaining()) {
        auto start = std::make_shared<network::protocol::LevelEventPacket>();
        start->evid = network::protocol::LevelEventPacket::EVENT_START_RAIN;
        start->data = (int32_t)rain_strength_;
        p->sendPacket(start);
    }
    if (isThundering()) {
        auto start = std::make_shared<network::protocol::LevelEventPacket>();
        start->evid = network::protocol::LevelEventPacket::EVENT_START_THUNDER;
        start->data = (int32_t)thunder_strength_;
        p->sendPacket(start);
    }
}

void World::setWeather(int state, int32_t durationTicks) {
    if (state < WEATHER_CLEAR || state > WEATHER_THUNDER)
        state = WEATHER_CLEAR;
    // Cancellable weather change (F4): cancelling keeps the current
    // state; the rain cycle re-attempts on a later tick.
    {
        event::world::WeatherChangeEvent ev(this, weather_state_, state);
        event::EventManager::get().call(ev);
        if (ev.isCancelled())
            return;
    }
    bool changed = (weather_state_ != state);
    weather_state_ = state;
    weather_ticks_left_ = durationTicks > 0 ? durationTicks : -1;
    rain_strength_ = 90000 + (uint32_t)(rand() % 20001);
    thunder_strength_ = 30000 + (uint32_t)(rand() % 10001);
    for (auto& p : Server::getInstance().playersSnapshotRef()) {
        if (p && p->spawned() && p->getWorld() == this)
            sendWeatherTo(p.get());
    }
    if (changed) {
        static const char* kNames[4] = {"clear", "rain", "rain+thunder", "thunder"};
        utils::MainLogger::get().info(
            std::string("[Weather] World '") + cfg_.name + "' -> " + kNames[state] +
            (weather_ticks_left_ > 0 ? " (" + std::to_string(weather_ticks_left_ / 20) + "s)"
                                     : ""));
    }
}

namespace {

class LightningRemovalTask : public scheduler::Task {
  public:
    LightningRemovalTask(int64_t eid, std::string worldName)
        : eid_(eid), world_name_(std::move(worldName)) {
    }
    void onRun() override {
        auto rm = std::make_shared<network::protocol::RemoveEntityPacket>();
        rm->eid = eid_;
        for (auto& p : Server::getInstance().playersSnapshotRef()) {
            if (!p || !p->spawned())
                continue;
            world::World* w = p->getWorld();
            // Match by name: holding a World* here dangles when the world is
            // unloaded during the 20-tick delay.
            if (w && w->name() == world_name_)
                p->sendPacket(rm);
        }
    }

  private:
    int64_t eid_;
    std::string world_name_; // Survives a world unload without dangling.
};

} // namespace

void World::spawnLightning(double x, double y, double z, bool withFire) {
    int64_t eid = Server::getInstance().allocateEid();

    auto add = std::make_shared<network::protocol::AddEntityPacket>();
    add->eid = eid;
    add->type = network::protocol::AddEntityPacket::TYPE_LIGHTNING;
    add->x = (float)x;
    add->y = (float)y;
    add->z = (float)z;
    auto exp = std::make_shared<network::protocol::ExplodePacket>();
    exp->x = (float)x;
    exp->y = (float)y;
    exp->z = (float)z;
    exp->radius = 10.0f;
    // The strike's thunder has no LevelEventPacket event id on the 1.1.x
    // wire — it plays through the named-sound channel (the era reference
    // Lightning broadcast: "ambient.weather.lightning.impact").
    auto thunder = std::make_shared<network::protocol::PlaySoundPacket>();
    thunder->sound = "ambient.weather.lightning.impact";
    thunder->x = (float)x;
    thunder->y = (float)y;
    thunder->z = (float)z;
    thunder->volume = 500.0f;
    thunder->pitch = 1.0f;
    for (auto& p : Server::getInstance().playersSnapshotRef()) {
        if (p && p->spawned() && p->getWorld() == this) {
            p->sendPacket(add);
            p->sendPacket(exp);
            p->sendPacket(thunder);
        }
    }

    // Despawn (: age > 20 ticks).
    scheduler::ServerScheduler::get().scheduleSync(
        std::make_shared<LightningRemovalTask>(eid, name()), 20);

    if (Server::getInstance().difficulty() > 0) {
        for (auto& p : Server::getInstance().playersSnapshotRef()) {
            if (!p || !p->spawned())
                continue;
            if (p->getWorld() != this)
                continue; // Same world.
            const auto& pos = p->getNextPosition();
            if (std::fabs(pos.x - x) > 4.0 || std::fabs(pos.y - y) > 3.0 ||
                std::fabs(pos.z - z) > 4.0)
                continue;
            p->attack(8.0f + (float)(std::rand() % 13));
            p->setOnFire(3 + std::rand() % 6);
        }
    }

    if (withFire) {
        int32_t bx = (int32_t)std::floor(x);
        int32_t bz = (int32_t)std::floor(z);
        int32_t by = (int32_t)std::floor(y);
        if (by >= 0 && by <= 255 && isChunkLoaded(bx, bz)) {
            uint8_t at = getBlockId(bx, by, bz);
            uint8_t below = by > 0 ? getBlockId(bx, by - 1, bz) : static_cast<uint8_t>(block::AIR);
            bool below_liquid = (below == block::WATER || below == block::FLOWING_WATER ||
                                 below == block::LAVA || below == block::FLOWING_LAVA);
            if ((at == block::AIR || at == block::TALL_GRASS) && !below_liquid) {
                setBlock(bx, by, bz, block::FIRE, 0);
                auto up = std::make_shared<network::protocol::UpdateBlockPacket>();
                up->x = bx;
                up->z = bz;
                up->y = (uint8_t)by;
                up->blockId = block::FIRE;
                up->flags = network::protocol::UpdateBlockPacket::FLAG_ALL_PRIORITY;
                for (auto& p : Server::getInstance().playersSnapshotRef()) {
                    if (p && p->spawned() && p->getWorld() == this)
                        p->sendPacket(up);
                }
            }
        }
    }
}

void World::strikeRandomPlayerLightning() {
    const auto& players = Server::getInstance().playersSnapshotRef();
    Player* target = nullptr;
    for (auto& p : players) {
        if (p && p->spawned() && p->getWorld() == this) {
            target = p.get();
            break;
        }
    }
    if (!target)
        return;

    const auto& tpos = target->getNextPosition();
    int32_t bx = (int32_t)std::floor(tpos.x) + (std::rand() % 129 - 64);
    int32_t bz = (int32_t)std::floor(tpos.z) + (std::rand() % 129 - 64);
    if (!isChunkLoaded(bx, bz))
        return; // The strike landed outside the loaded world.
    mcp_chunk_t* c = chunks_.getChunkIfLoaded(bx >> 4, bz >> 4);
    if (!c || !c->height_map)
        return;
    // height_map = topmost light-blocking block + 1 => first AIR and.
    int32_t y = c->height_map[((bz & 15) << 4) | (bx & 15)];
    if (y <= 0 || y > 255)
        return;
    spawnLightning((double)bx + 0.5, (double)y, (double)bz + 0.5, /*withFire=*/true);
}

void World::doWeatherTick(uint64_t current_tick) {
    // 1. Duration countdown.
    if (weather_ticks_left_ > 0) {
        if (--weather_ticks_left_ <= 0)
            setWeather(WEATHER_CLEAR);
    }

    if (isThundering() && current_tick >= next_lightning_tick_) {
        next_lightning_tick_ = current_tick + LIGHTNING_STRIKE_INTERVAL;
        strikeRandomPlayerLightning();
    }

    if (!isRaining())
        return;

    // 2. Fire sweep (only while raining).
    auto coords = chunks_.loadedChunkCoords();
    if (coords.empty())
        return;
    int extinguished = 0;
    for (int i = 0; i < WEATHER_CHUNKS_PER_TICK && extinguished < MAX_EXTINGUISH_PER_TICK; ++i) {
        const auto& [cx, cz] = coords[(rain_scan_offset_ + (uint64_t)i) % coords.size()];
        mcp_chunk_t* c = chunks_.getChunkIfLoaded(cx, cz);
        if (!c)
            continue;

        for (uint8_t sy = 0; sy < 16; ++sy) {
            mcp_chunk_section_t* sec = c->sections[sy];
            if (!sec || !sec->blocks)
                continue;
            if (!std::memchr(sec->blocks, (int)block::FIRE, 4096))
                continue;

            for (int j = 0; j < 4096 && extinguished < MAX_EXTINGUISH_PER_TICK; ++j) {
                if (sec->blocks[j] != (uint8_t)block::FIRE)
                    continue;
                int lx = j & 15;
                int lz = (j >> 4) & 15;
                int32_t y = ((int32_t)sy << 4) | (j >> 8);
                int32_t h = c->height_map ? c->height_map[(lz << 4) | lx] : 256;
                if (y < h)
                    continue;
                int32_t wx = (cx << 4) | lx;
                int32_t wz = (cz << 4) | lz;
                setBlock(wx, y, wz, block::AIR, 0);
                auto up = std::make_shared<network::protocol::UpdateBlockPacket>();
                up->x = wx;
                up->z = wz;
                up->y = (uint8_t)y;
                up->blockId = block::AIR;
                up->blockData = 0;
                up->flags = network::protocol::UpdateBlockPacket::FLAG_ALL_PRIORITY;
                for (auto& p : Server::getInstance().playersSnapshotRef()) {
                    if (p && p->spawned() && p->getWorld() == this)
                        p->sendPacket(up);
                }
                ++extinguished;
            }
        }
    }
    rain_scan_offset_ += WEATHER_CHUNKS_PER_TICK;

    // 3. One rate-limited log line so operators can SEE the feature work.
    if (extinguished > 0 &&
        current_tick - last_fire_extinguish_log_ >= FIRE_EXTINGUISH_LOG_INTERVAL) {
        last_fire_extinguish_log_ = current_tick;
        utils::MainLogger::get().info("[Weather] Rain extinguished " +
                                      std::to_string(extinguished) + " fire block(s) in level '" +
                                      cfg_.name + "'");
    }
}

} // namespace cursestone::world
