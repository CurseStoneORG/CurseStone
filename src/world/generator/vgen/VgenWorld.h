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
// CurseStone | vgen — world-surface shim (LevelChunk / Level / Dimension /

#pragma once
#include "cursestone/CsExport.h"
#include "vgen/Vanilla.h"
#include "vgen/Blocks.h"
#include "vgen/Random.h"
#include "vgen/Direction.h"
#include "vgen/Facing.h"
#include "vgen/biome/BiomeSource.h"
#include "vgen/material/Material.h"
#include "world/generator/NeighborChunkIO.h"
#include <stdint.h>

namespace vgen {

class CS_API LevelChunk;
class CS_API Level;
class CS_API Dimension;
class CS_API BlockSource;
class CS_API VgenSource;
class CS_API Biome;
class CS_API BlockEntity { public: virtual ~BlockEntity() = default; };
class CS_API Entity;
class CS_API Player;

// opaque stubs — the generator never touches real entities.
// Spell these as `class` (like every upstream forward declaration does):
// MSVC mangles class and struct differently (V vs U), so a struct spelling
// here splits the symbol set between translation units that saw the shim
// first and ones that saw an upstream header first (LNK2019 on the feature
// constructors).
class CS_API Entity {
public:
        virtual ~Entity() = default;
};
class CS_API Player : public Entity {};

// ---------------------------------------------------------------------------
// Terrain feed — implemented by VgenSource.
// ---------------------------------------------------------------------------
class CS_API ITerrainFeed {
public:
        virtual ~ITerrainFeed() = default;
        // Terrain-only chunk for (cx,cz); may come from the cache or be
        // generated on demand. The shared_ptr keeps it alive while the
        // caller copies from it: cache eviction erases the map entry but
        // the object itself only dies with the last user, so a worker
        // can never copy from a chunk another worker just evicted.
        virtual std::shared_ptr<LevelChunk> acquireTerrain(int cx, int cz) = 0;
        // Deliver a write aimed outside the center chunk: applied to the
        // live chunk when one exists, queued for that chunk's populate /
        // install otherwise. Keeps cross-chunk features (trees, lakes,
        // structure pieces) whole no matter what order chunks generate in.
        virtual void commitNeighborWrite(int cx, int cz, uint32_t index, uint8_t id, uint8_t data) = 0;
        // Whole-batch delivery (one store-lock pass per target chunk on
        // the sink side). Order within the batch is the populate's
        // program order; the sink applies it or parks it as one group.
        // Default: per-entry commitNeighborWrite.
        virtual void commitNeighborWriteBatch(
            int cx, int cz,
            const std::vector<cursestone::world::generator::NeighborWrite>& writes) {
                for (const auto& w : writes)
                        commitNeighborWrite(cx, cz, w.index, w.id, w.data);
        }
        // Deliver a tile-entity NBT blob aimed outside the center chunk
        // (structure chests): lands in the live chunk's tile_entities with
        // its registry tile created, or parks beside that chunk's block
        // spills until it installs. A chest block and its tile blob take
        // the SAME route, so a spilled chest can never end up block-without-
        // tile — the invisible-chest bug.
        virtual void commitNeighborTile(int cx, int cz, const std::vector<uint8_t>& blob) = 0;
        // Replay every spill recorded for (cx,cz) into `center`.
        virtual void applySpill(LevelChunk& center, int cx, int cz) = 0;
        virtual Level& getLevel() = 0;
        virtual Dimension& getDimension() = 0;
};

// ---------------------------------------------------------------------------
// LevelChunk — virtual 16x128x16 chunk in BlockVolume layout
// ([x][z][y]: index = y + (z + x*16) * 128).
// ---------------------------------------------------------------------------
class CS_API LevelChunk {
public:
        LevelChunk(Level& level, Dimension& dimension, const ChunkPos& pos);

        static const int kWidth = 16;
        static const int kHeight = 128;
        static const int kVolume = 16 * 128 * 16;

        BlockID mBlocks[kVolume];
        NibblePair mData[kVolume / 2];
        Biome* mBiomes[256];
        int mHeightmap[256];
        int mRainHeights[256];
        ChunkPos mPos;
        Level* mLevel = nullptr;
        Dimension* mDimension = nullptr;

        // Tile-entity NBT blobs (structure chests) queued while this chunk
        // was the population center. VgenSource flushes them into the real
        // chunk's tile_entities right after the virtual volume is copied
        // out; a blob parked by commitNeighborTile for a not-yet-populated
        // chunk is drained here at that chunk's populate start.
        std::vector<std::vector<uint8_t>> mPendingTiles;
        void addPendingTile(std::vector<uint8_t>&& blob) {
                mPendingTiles.push_back(std::move(blob));
        }

        const ChunkPos& getPosition() const { return mPos; }
        BlockPos getMin() const { return BlockPos(mPos.x * 16, 0, mPos.z * 16); }
        BlockPos getMax() const { return BlockPos(mPos.x * 16 + 15, 127, mPos.z * 16 + 15); }
        Level& getLevel() const { return *mLevel; }
        Dimension& getDimension() const { return *mDimension; }

        int getAllocatedHeight() const { return kHeight; }

        Biome* getBiome(const ChunkBlockPos& p) const {
                return mBiomes[p.index2D()];
        }
        void setBiome(Biome& biome, const ChunkBlockPos& p) {
                mBiomes[p.index2D()] = &biome;
        }

        BlockID getBlock(const ChunkBlockPos& p) const {
                return mBlocks[(uint32_t)p.y + ((uint32_t)p.z + (uint32_t)p.x * 16) * 128];
        }
        DataID getData(const ChunkBlockPos& p) const {
                uint32_t idx = (uint32_t)p.y + ((uint32_t)p.z + (uint32_t)p.x * 16) * 128;
                const NibblePair& pair = mData[idx / 2];
                return idx % 2 == 0 ? (DataID)pair.first : (DataID)pair.second;
        }
        void setBlock(const ChunkBlockPos& p, BlockID id) {
                uint32_t col = ((uint32_t)p.z + (uint32_t)p.x * 16) * 128;
                uint32_t idx = (uint32_t)p.y + col;
                uint8_t oldId = (uint8_t)mBlocks[idx];
                mBlocks[idx] = id;
                const int slot = p.x | (p.z << 4);
                mRainHeights[slot] = -999;
                // Incremental heightmap update — same result as rescanning the
                // whole column, O(1) for the common cases:
                //   * invariant: blocks[mHeightmap-1] is the topmost block with
                //     mLightBlock != 0 and every block above it is transparent;
                //   * placing an opaque block at/above the top raises the map;
                //   * clearing exactly the top block rescans downward from it.
                // Decorators and structures write thousands of blocks per
                // chunk, so the per-write column rescan dominated generation.
                uint8_t nl = Block::mLightBlock[(uint8_t)id.value];
                if (nl != 0) {
                        if ((int)p.y >= mHeightmap[slot])
                                mHeightmap[slot] = (int)p.y + 1;
                } else if (Block::mLightBlock[oldId] != 0 && (int)p.y == mHeightmap[slot] - 1) {
                        int y = p.y;
                        while (y > 0 && Block::mLightBlock[(uint8_t)mBlocks[(uint32_t)(y - 1) + col]] == 0)
                                --y;
                        mHeightmap[slot] = y;
                }
                // Rain-height cache: precise update, same contract as the
                // heightmap above — the cached value always equals what a
                // fresh top-down scan would find, so decorates that read
                // neighbour columns between writes stay correct without
                // rescanning 128 blocks after every single write.
                if (mRainHeights[slot] != -999) {
                        if (Block::mStopsRain[(uint8_t)id.value]) {
                                if ((int)p.y + 1 > mRainHeights[slot])
                                        mRainHeights[slot] = (int)p.y + 1;
                        } else if ((int)p.y == mRainHeights[slot] - 1) {
                                // The previous stopper became passable: the
                                // new height is the first stopper strictly
                                // below it. Like the scan above, a stopper
                                // at y == 0 never counts (the scan exits
                                // before reading it), so h lands at 0.
                                int y = p.y - 1;
                                while (y > 0 && !Block::mStopsRain[(uint8_t)mBlocks[(uint32_t)y + col]])
                                        --y;
                                mRainHeights[slot] = y > 0 ? y + 1 : 0;
                        }
                }
        }
        void setData(const ChunkBlockPos& p, DataID v) {
                uint32_t idx = (uint32_t)p.y + ((uint32_t)p.z + (uint32_t)p.x * 16) * 128;
                NibblePair& pair = mData[idx / 2];
                if (idx % 2 == 0)
                        pair.first = (uint8_t)v;
                else
                        pair.second = (uint8_t)v;
        }

        // RandomLevelSource::loadChunk shovels the whole BlockVolume in one go;
        // both use the same [x][z][y] layout, so these are memcpys.
        void setAllBlockIDs(const BlockID* src, int height);
        void setAllBlockData(const NibblePair* src, int height);

        void recalcHeightmap();
        const BlockPos getTopRainBlockPos(const ChunkBlockPos& pos);
        Height getAboveTopSolidBlock(const ChunkBlockPos& start, bool dimensionShowsSky,
                                     bool includeWater, bool includeLeaves) const;
        // vanilla defers a light update for lava placed during carving;
        // the engine recomputes light after generation, so this is a no-op
        void deferLightEmitter(const BlockPos& pos) { (void)pos; }
};

// ---------------------------------------------------------------------------
// Level / Dimension
// ---------------------------------------------------------------------------
class CS_API Level {
public:
        Level(RandomSeed seed) : mSeed(seed) {}
        RandomSeed getSeed() const { return mSeed; }
        Dimension& getDimension() { return *mDimension; }
        void _setDimension(Dimension* d) { mDimension = d; }

private:
        RandomSeed mSeed;
        Dimension* mDimension = nullptr;
};

struct CS_API LightLayer {
        int get(int, int, int) const { return 15; }
};

class CS_API Dimension {
public:
        Dimension(Level& level, BiomeSource* biomes)
            : mLevel(level), mBiomes(biomes) {}
        const LightLayer& getSkyLightLayer() const { return mSkyLight; }
        int getSpawnYPosition() const { return mSeaLevel; }
        BiomeSource& getBiomes() const { return *mBiomes; }
        Height getSeaLevel() const { return mSeaLevel; }
        Level& getLevel() const { return mLevel; }
        void _setSeaLevel(Height h) { mSeaLevel = h; }

private:
        Level& mLevel;
        BiomeSource* mBiomes = nullptr;
        Height mSeaLevel = 63;
        LightLayer mSkyLight;
};

// ---------------------------------------------------------------------------
// BlockSource — 3x3 virtual neighborhood read/write surface.
// ---------------------------------------------------------------------------
class CS_API BlockSource {
public:
        BlockSource(ITerrainFeed& feed, LevelChunk& center);
        ~BlockSource();

        Level& getLevel() const;
        Dimension& getDimension() const;
        BiomeSource& getBiomes() const;
        int getMaxHeight() const { return 128; }
        int getSeaLevel() const { return 63; }

        Biome& getBiome(const BlockPos& pos) const;

        BlockID getBlockID(const BlockPos& pos) const;
        BlockID getBlockID(int x, int y, int z) const;
        DataID getData(const BlockPos& pos) const;
        const Block& getBlock(const BlockPos& pos) const;
        FullBlock getBlockAndData(const BlockPos& pos) const;
        const Material& getMaterial(const BlockPos& pos) const;
        const Material& getMaterial(int x, int y, int z) const {
                return getMaterial(BlockPos(x, y, z));
        }
        bool isEmptyBlock(const BlockPos& pos) const;
        bool isEmptyBlock(int x, int y, int z) const {
                return isEmptyBlock(BlockPos(x, y, z));
        }
        bool isSolidBlockingBlock(const BlockPos& pos) const;
        int getBrightness(const BlockPos& pos) const;
        int getBrightness(const LightLayer& layer, const BlockPos& pos) const {
                (void)layer;
                return getBrightness(pos);
        }
        int getHeightmap(const BlockPos& pos) const;
        BlockSource& getRegion(const BlockPos& pos) const { return const_cast<BlockSource&>(*this); }

        bool setBlockAndData(const BlockPos& pos, BlockID id, int flags,
                             Entity* placer = nullptr);
        bool setBlockAndData(const BlockPos& pos, BlockID id, DataID data, int flags,
                             Entity* placer = nullptr);
        // No default on flags (matches upstream BlockSource.h): a 5-argument
        // call like setBlockAndData(x, y, z, id, FLAGS) must resolve to the
        // (x, y, z, FullBlock, flags) overload — the upstream meaning — not
        // silently turn the flag into block data. The default made both
        // overloads viable for that shape and clang/MSVC (C2666) reject the
        // resulting similar-conversions tie.
        bool setBlockAndData(int x, int y, int z, BlockID id, DataID data,
                             int flags) {
                return setBlockAndData(BlockPos(x, y, z), id, data, flags);
        }
        bool setBlockAndData(const BlockPos& pos, const FullBlock& block, int flags,
                             Entity* placer = nullptr);
        bool setBlockAndData(int x, int y, int z, const FullBlock& block, int flags) {
                return setBlockAndData(BlockPos(x, y, z), block, flags);
        }
        void removeBlock(const BlockPos& pos);
        void removeBlock(int x, int y, int z) { removeBlock(BlockPos(x, y, z)); }

        // Queue a tile-entity NBT blob for the chunk owning `pos`. Blobs
        // for the center chunk park on it and are flushed into the real
        // chunk at the end of populate; neighbor blobs go through the
        // feed's commitNeighborTile (same live-or-park decision as the
        // neighbor block writes). This is what keeps generated chests
        // visible AND lootable: the tile blob reaches tile_entities, the
        // chunk stream carries the BlockEntityDataPacket out of it.
        bool addTileEntity(const BlockPos& pos, std::vector<uint8_t>&& blob);

        BlockSource* getExistingChunk(const ChunkPos& cp) { return this; } // shim
        const BlockPos getTopRainBlockPos(const BlockPos& pos) const;
        bool shouldFreezeIgnoreNeighbors(const BlockPos& pos) const;
        bool shouldFreeze(const BlockPos& pos, bool checkNeighbors) const;
        LevelChunk* getChunkAt(const BlockPos& pos) const;
        BlockSource* getBlockSource(const BlockPos&) { return this; }

        Height getAboveTopSolidBlock(const BlockPos& pos, bool includeWater = false,
                                     bool includeLeaves = false);
        Height getAboveTopSolidBlock(int x, int z, bool includeWater = false,
                                     bool includeLeaves = false);
        BlockPos getHeightmapPos(const BlockPos& xzPos) const;
        Height getHeightmap(int x, int z) const;
        // StructurePiece queries tile entities during generation; the shim has none.
        bool hasBlock(const BlockPos& pos) const {
                return !isEmptyBlock(pos);
        }
        BlockEntity* getBlockEntity(const BlockPos& pos) const {
                (void)pos;
                return nullptr;
        }

        LevelChunk& centerChunk() const { return mCenter; }

private:
        LevelChunk* _chunkAt(int cx, int cz) const;
        LevelChunk* _chunkAtBlock(int x, int z) const;
        bool _writeBlock(LevelChunk& c, const ChunkBlockPos& p, BlockID id, DataID data,
                         bool recordSpill);
        // Delivers every buffered out-of-center write: one commit per
        // touched neighbour chunk, at the end of populate (BlockSource is
        // stack-local to one populate, so the destructor is the natural
        // flush point and is exception-safe).
        void flushNeighborWrites();

        ITerrainFeed& mFeed;
        LevelChunk& mCenter;
        // Lazy 3x3 neighbourhood: slot [dx][dz] (dx/dz in 0..2, [1][1] is the
        // center) is acquired on FIRST ACCESS — acquireTerrain builds the
        // neighbour's terrain if the cache misses, then acquireScratchNeighbor
        // copies it into a private scratch snapshot. Features that never read
        // a neighbour (interior chunks, plains without border features) no
        // longer pay that neighbour's terrain build on THIS worker: the build
        // happens later, on the neighbour's own populate task, off this
        // chunk's critical path. Output-identical: acquireTerrain is
        // deterministic and cache-backed, so a slot reads the same bytes
        // eager or lazy, and writes still go through the same spill path.
        // Single-threaded per populate (each BlockSource is stack-local to
        // one worker task), so plain mutable fields are enough.
        struct NeighborSlot {
                LevelChunk* snapshot = nullptr; // private scratch copy; null = not acquired yet
        };
        mutable NeighborSlot mSlots[3][3];
        // Out-of-center block writes buffered per neighbour slot until the
        // end of populate. The spill decision (live write vs parked spill)
        // then costs ONE store-lock pass per touched neighbour instead of
        // one per cell. Order within a slot is the populate's program
        // order, and every entry carries the populate's rank at delivery,
        // so the parked-spill bytes and replay order are identical to the
        // per-write path.
        std::vector<cursestone::world::generator::NeighborWrite>
            mNeighborWrites[3][3];
};

} // namespace vgen
