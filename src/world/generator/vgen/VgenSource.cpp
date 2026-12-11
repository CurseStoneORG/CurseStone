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
// CurseStone | vgen — VgenSource implementation.

#include "world/generator/vgen/VgenSource.h"
#include "world/performance/GenerationProfiler.h"
#include "world/generator/vgen/Blocks.h"
#include "world/generator/vgen/material/Material.h"
#include "world/generator/vgen/feature/LakeFeature.h"
#include "vgen/biome/PlainsBiome.h"
#include "tile/TileFactory.h"
#include "world/format/Chunk.h"
#include "world/format/ChunkSection.h"
#include <float.h>
#include <math.h>
#include <string.h>

namespace cursestone::world::generator {

using vgen::Block;
using vgen::BlockPos;
using vgen::BlockVolume;
using vgen::ChunkPos;
using vgen::LevelChunk;

// Reference-order rank of the populate running on THIS thread. Spills are
// tagged with it at queue time (see queueSpill) so the replay can apply
// exactly the writes the vanilla chunk order would have made before this
// populate, in that order — independent of worker timing. Set at populate
// entry; queueSpill only runs inside a populate, so the stale value after
// return is never read.
namespace {
thread_local uint64_t tPopulateRank = 0;

}

// ---------------------------------------------------------------------------
// Construction — vanilla RandomLevelSource ctor (noise init order matters:
// every noise ctor draws from the same RNG sequentially).
// ---------------------------------------------------------------------------
static int ensureBiomes() {
        static bool done = false;
        if (!done) {
                vgen::Block::initBlocks();
                vgen::Material::initMaterials();
                vgen::Biome::initBiomes();
                done = true;
        }
        return 0;
}

VgenSource::VgenSource(int64_t seed)
    : mSeed(seed),
      mLevel((ensureBiomes(), (vgen::RandomSeed)(uint64_t)seed)),
      mBiomeSource((vgen::RandomSeed)(uint64_t)seed, vgen::GeneratorType::Overworld),
      mDimension(mLevel, &mBiomeSource) {

        // Seed-dependent biome state (mesa clay band layout).
        vgen::Biome::refreshBiomes((vgen::RandomSeed)(uint64_t)seed);

        vgen::Random random((vgen::RandomSeed)(uint64_t)seed);
        minLimitPerlinNoise.reset(new vgen::PerlinNoise(random, 16));
        maxLimitPerlinNoise.reset(new vgen::PerlinNoise(random, 16));
        mainPerlinNoise.reset(new vgen::PerlinNoise(random, 8));
        surfaceNoise.reset(new vgen::PerlinSimplexNoise(random, 4));
        scaleNoise.reset(new vgen::PerlinNoise(random, 10));
        depthNoise.reset(new vgen::PerlinNoise(random, 16));
        forestNoise.reset(new vgen::PerlinNoise(random, 8));

        for (auto xb : vgen::range_incl(-2, 2)) {
                for (auto zb : vgen::range_incl(-2, 2)) {
                        float weight = 10.0f / vgen::Math::sqrt(xb * xb + zb * zb + 0.2f);
                        biomeWeights[xb + 2 + (zb + 2) * 5] = weight;
                }
        }
}

VgenSource::~VgenSource() {
        mTerrainCache.clear(); // shared_ptr frees chunks with no other users
}

// ---------------------------------------------------------------------------
// Per-worker scratch
// ---------------------------------------------------------------------------
VgenSource::ThreadData& VgenSource::threadData() {
        static thread_local ThreadData td;
        return td;
}

// ---------------------------------------------------------------------------
// Terrain pipeline — verbatim from RandomLevelSource.cpp
// ---------------------------------------------------------------------------
namespace Gen {
        static const int CHUNK_HEIGHT = 8;
        static const int CHUNK_WIDTH = 4;
        static const int CHUNKCOUNT_XZ = 16 / CHUNK_WIDTH;
        static const int CHUNKCOUNT_Y = vgen::LEVEL_GEN_HEIGHT / CHUNK_HEIGHT;
        static const int NOISE_SIZE_X = CHUNKCOUNT_XZ + 1;
        static const int NOISE_SIZE_Y = vgen::LEVEL_GEN_HEIGHT / CHUNK_HEIGHT + 1;
        static const int NOISE_SIZE_Z = CHUNKCOUNT_XZ + 1;
} // namespace Gen

void VgenSource::getHeights(float* noiseBuffer, vgen::Biome** biomes, int x, int y, int z) {
        const float coordinateScale = 1 * 684.412f;
        const float heightScale = 1 * 684.412f;
        const float upperLimitScale = 512.0f;
        const float lowerLimitScale = 512.0f * 0.5f;

        const int noiseSize2d = Gen::NOISE_SIZE_X * Gen::NOISE_SIZE_Y;
        vgen::Vec2 noisePos2D((float)x, (float)z);

        float* depthRegion = (float*)alloca(sizeof(float) * noiseSize2d);
        const int noiseSize3d = Gen::NOISE_SIZE_X * Gen::NOISE_SIZE_Y * Gen::NOISE_SIZE_Z;
        vgen::Vec3 noisePos((float)x, (float)y, (float)z);
        float* mainNoiseRegion = (float*)alloca(sizeof(float) * noiseSize3d);
        float* minLimitRegion = (float*)alloca(sizeof(float) * noiseSize3d);
        float* maxLimitRegion = (float*)alloca(sizeof(float) * noiseSize3d);
        {
            // Tight scope around the four octave-region calls only: the
            // rest of getHeights (biome weighting + the y interpolation)
            // is its own cost and stays inside the terrain stage.
            performance::ScopedStage noiseTimer(performance::Stage::Noise);
            depthNoise->getRegion(depthRegion, noisePos2D, Gen::NOISE_SIZE_X, Gen::NOISE_SIZE_Z, vgen::Vec2(200.0, 200.0), 0.5);

            mainPerlinNoise->getRegion(mainNoiseRegion, noisePos, Gen::NOISE_SIZE_X, Gen::NOISE_SIZE_Y, Gen::NOISE_SIZE_Z,
                                       vgen::Vec3(coordinateScale / 80.0f, heightScale / 160.0f, coordinateScale / 80.0f));

            minLimitPerlinNoise->getRegion(minLimitRegion, noisePos, Gen::NOISE_SIZE_X, Gen::NOISE_SIZE_Y, Gen::NOISE_SIZE_Z,
                                           vgen::Vec3(coordinateScale, heightScale * 1.25f, coordinateScale));

            maxLimitPerlinNoise->getRegion(maxLimitRegion, noisePos, Gen::NOISE_SIZE_X, Gen::NOISE_SIZE_Y, Gen::NOISE_SIZE_Z,
                                           vgen::Vec3(coordinateScale, heightScale, coordinateScale));
        }

        x = z = 0;

        int noiseBufIndex = 0;
        int pp = 0;

        const float baseSize = 17.0f / 2.0f;

        for (auto xx : vgen::range(Gen::NOISE_SIZE_X)) {
                for (auto zz : vgen::range(Gen::NOISE_SIZE_Z)) {
                        float scaleSum = 0;
                        float depthSum = 0;
                        float weightSum = 0;

                        int rr = 1;

                        // [RH] Perform a 5x5 approximately-gaussian smoothing kernel in order to make biome
                        //      height transitions less abrupt
                        vgen::Biome* middleBiome = biomes[(xx + 2) + (zz + 2) * (Gen::NOISE_SIZE_X + 5)];

                        for (auto xb : vgen::range_incl(-rr, rr)) {
                                for (auto zb : vgen::range_incl(-rr, rr)) {
                                        vgen::Biome* b = biomes[(xx + xb + 2) + (zz + zb + 2) * (Gen::NOISE_SIZE_X + 5)];
                                        float depth = b->mDepth;
                                        float scale = b->mScale;
                                        // We should never have amplified biomes in Pocket Edition
                                        float weight = biomeWeights[xb + 2 + (zb + 2) * 5] / (depth + 2);
                                        if (b->mDepth > middleBiome->mDepth) {
                                                weight /= 2;
                                        }
                                        scaleSum += scale * weight;
                                        depthSum += depth * weight;
                                        weightSum += weight;
                                }
                        }
                        scaleSum /= weightSum;
                        depthSum /= weightSum;

                        scaleSum = scaleSum * 0.9f + 0.1f;
                        depthSum = (depthSum * 4 - 1) / 8.0f;

                        float rdepth = (depthRegion[pp] / 8000.0f);
                        if (rdepth < 0) {
                                rdepth = -rdepth * 0.3f;
                        }
                        rdepth = rdepth * 3.0f - 2.0f;

                        if (rdepth < 0) {
                                rdepth /= 2;
                                if (rdepth < -1) {
                                        rdepth = -1;
                                }
                                rdepth /= 1.4f;
                                rdepth /= 2;
                        } else {
                                if (rdepth > 1) {
                                        rdepth = 1;
                                }
                                rdepth /= 8;
                        }

                        pp++;

                        float depth = depthSum;
                        float scale = scaleSum;
                        depth += rdepth * 0.2f;
                        depth = depth * baseSize / 8.0f;

                        float yCenter = baseSize + depth * 4;

                        for (auto yy : vgen::range(Gen::NOISE_SIZE_Y)) {
                                float yOffs = ((yy - (yCenter)) * 12 * 128 / vgen::LEVEL_GEN_HEIGHT) / scale;

                                if (yOffs < 0) {
                                        yOffs *= 4;
                                }

                                float blendMin = minLimitRegion[noiseBufIndex] / lowerLimitScale;
                                float blendMax = maxLimitRegion[noiseBufIndex] / upperLimitScale;

                                float blendFactor = (mainNoiseRegion[noiseBufIndex] / 10 + 1) / 2;
                                float val = vgen::Math::clampedLerp(blendMin, blendMax, blendFactor) - yOffs;

                                // [RH] If we're in the 4 noise segments, decrease 'val' somewhat sharply in order
                                //      to ensure that there aren't truncated mountain peaks at the top of the terrain.
                                if (yy > Gen::NOISE_SIZE_Y - 4) {
                                        float slide = (yy - (Gen::NOISE_SIZE_Y - 4)) / (4 - 1.0f);
                                        val = val * (1 - slide) + -10 * slide;
                                }

                                noiseBuffer[noiseBufIndex] = val;
                                noiseBufIndex++;
                        }
                }
        }
}

void VgenSource::prepareHeights(BlockVolume& blocks, int xOffs, int zOffs, ThreadData& td) {
        static const int kNoiseBufLen = Gen::NOISE_SIZE_X * Gen::NOISE_SIZE_Y * Gen::NOISE_SIZE_Z;
        static const int kBiomeCount = 10 * 10;

        float noiseBuffer[kNoiseBufLen];
        vgen::Biome* biomes[kBiomeCount];

        mDimension.getBiomes().fillRawBiomeData(biomes, xOffs * Gen::CHUNK_WIDTH - 2, zOffs * Gen::CHUNK_WIDTH - 2);
        getHeights(noiseBuffer, biomes, xOffs * Gen::CHUNKCOUNT_XZ, 0, zOffs * Gen::CHUNKCOUNT_XZ);

        auto levelHeightBits = (int)vgen::Math::log2((float)blocks.getHeight());

        for (auto xc : vgen::range(Gen::CHUNKCOUNT_XZ)) {
                int xCurr = xc * Gen::NOISE_SIZE_Z;
                int xNext = (xc + 1) * Gen::NOISE_SIZE_Z;

                for (auto zc : vgen::range(Gen::CHUNKCOUNT_XZ)) {
                        int xzMinMin = (xCurr + zc) * Gen::NOISE_SIZE_Y;
                        int xzMinMax = (xCurr + zc + 1) * Gen::NOISE_SIZE_Y;
                        int xzMaxMin = (xNext + zc) * Gen::NOISE_SIZE_Y;
                        int xzMaxMax = (xNext + zc + 1) * Gen::NOISE_SIZE_Y;

                        for (auto yc : vgen::range(Gen::CHUNKCOUNT_Y)) {
                                float yStep = 1 / (float)Gen::CHUNK_HEIGHT;
                                float s0 = noiseBuffer[xzMinMin + yc];
                                float s1 = noiseBuffer[xzMinMax + yc];
                                float s2 = noiseBuffer[xzMaxMin + yc];
                                float s3 = noiseBuffer[xzMaxMax + yc];

                                float s0a = (noiseBuffer[xzMinMin + yc + 1] - s0) * yStep;
                                float s1a = (noiseBuffer[xzMinMax + yc + 1] - s1) * yStep;
                                float s2a = (noiseBuffer[xzMaxMin + yc + 1] - s2) * yStep;
                                float s3a = (noiseBuffer[xzMaxMax + yc + 1] - s3) * yStep;

                                for (auto y : vgen::range(Gen::CHUNK_HEIGHT)) {
                                        float xStep = 1 / (float)Gen::CHUNK_WIDTH;

                                        float _s0 = s0;
                                        float _s1 = s1;
                                        float _s0a = (s2 - s0) * xStep;
                                        float _s1a = (s3 - s1) * xStep;

                                        for (auto x : vgen::range(Gen::CHUNK_WIDTH)) {
                                                int offs = ((x + xc * Gen::CHUNK_WIDTH) << (levelHeightBits + 4)) |
                                                           ((0 + zc * Gen::CHUNK_WIDTH) << levelHeightBits) |
                                                           (yc * Gen::CHUNK_HEIGHT + y);
                                                offs -= blocks.getHeight();
                                                float zStep = 1 / (float)Gen::CHUNK_WIDTH;

                                                float val = _s0;
                                                float vala = (_s1 - _s0) * zStep;
                                                val -= vala;

                                                for (auto i : vgen::range(Gen::CHUNK_WIDTH)) {
                                                        UNUSED_VARIABLE(i);
                                                        if ((val += vala) > 0) {
                                                                blocks.setBlock(offs += blocks.getHeight(), Block::mStone->mID);
                                                        } else if (yc * Gen::CHUNK_HEIGHT + y < mDimension.getSeaLevel()) {
                                                                blocks.setBlock(offs += blocks.getHeight(), Block::mStillWater->mID);
                                                        } else {
                                                                blocks.setBlock(offs += blocks.getHeight(), vgen::BlockID::AIR);
                                                        }
                                                }
                                                _s0 += _s0a;
                                                _s1 += _s1a;
                                        }

                                        s0 += s0a;
                                        s1 += s1a;
                                        s2 += s2a;
                                        s3 += s3a;
                                }
                        }
                }
        }
}

void VgenSource::buildSurfaces(ThreadData& td, vgen::Random& random, BlockVolume& blocks,
                               LevelChunk& levelChunk, const ChunkPos& chunkPos) {
        // Vanilla reaches the noise origin through the implicit
        // BlockPos(const ChunkPos&) conversion, which scales by the world
        // chunk width of 16 blocks (LevelConstants.h). The local
        // Gen::CHUNK_WIDTH of 4 only widens the prepareHeights interpolation
        // lattice and must not leak here: sampling at *4 slid the surface
        // window 12 blocks into every neighbor, so each surface patch
        // contour repeated chunk after chunk, sliding and shrinking at the
        // borders. Sample at the chunk's world-block origin so the 16x16
        // windows tile the world with no overlap, like vanilla.
        vgen::Vec3 chunkBlockPos((float)(chunkPos.x * LevelChunk::kWidth), 0.f,
                                 (float)(chunkPos.z * LevelChunk::kWidth));
        surfaceNoise->getRegion(td.depthBuffer, vgen::Vec2(chunkBlockPos.x, chunkBlockPos.z), 16, 16,
                                vgen::Vec2(1.f / 8, 1.f / 8), 1.0f);

        vgen::ChunkBlockPos p;
        for (p.x = 0; p.x < 16; ++p.x) {
                for (p.z = 0; p.z < 16; ++p.z) {
                        BlockPos t = p + levelChunk.getMin();
                        levelChunk.getBiome(p)->buildSurfaceAt(
                            random, blocks, t, td.depthBuffer[p.index2D()], mDimension.getSeaLevel());
                }
        }
}

// ---------------------------------------------------------------------------
// Terrain chunk construction (vanilla loadChunk terrain half)
// ---------------------------------------------------------------------------
void VgenSource::generateTerrainInto(LevelChunk& lc, ThreadData& td) {
        const ChunkPos& p = lc.getPosition();

        // Terrain builds are CONTEXT-FREE: they run either from a chunk's own
        // generate() task or lazily inside another chunk's populate (a feature
        // touching a neighbour for the first time). A local Random seeded
        // exactly like the old `td.random.setSeed(...)` keeps the produced
        // bytes identical in both contexts AND can no longer disturb the
        // caller's populate RNG (ThreadData::random) mid-sequence — which is
        // what made neighbour-built-while-populating nondeterministic.
        vgen::Random terrainRandom((vgen::RandomSeed)(int64_t)(p.x * 341872712l + p.z * 132899541l)); //@fix

        memset(td.blockBuffer.data(), 0, sizeof(td.blockBuffer));

        BlockVolume box{vgen::buffer_span_mut<uint8_t>(td.blockBuffer.data(),
                                                       td.blockBuffer.data() + td.blockBuffer.size()),
                        16, vgen::LEVEL_GEN_HEIGHT, 16};

        {
            performance::ScopedStage biomeTimer(performance::Stage::BiomeFill);
            mDimension.getBiomes().fillBiomeData(&lc, lc.getMin().x, lc.getMin().z);
        }
        prepareHeights(box, p.x, p.z, td); //biomes, temperatures);
        {
            performance::ScopedStage surfaceTimer(performance::Stage::Surface);
            buildSurfaces(td, terrainRandom, box, lc, p);
        }

        {
            performance::ScopedStage cavesTimer(performance::Stage::Caves);
            td.caveFeature.apply(box, lc, mDimension, terrainRandom);
        }

        lc.setAllBlockIDs(box.blocks.begin(), box.getHeight());
        lc.setAllBlockData(box.data.begin(), box.getHeight());
        lc.recalcHeightmap();
}

// ---------------------------------------------------------------------------
// ITerrainFeed — terrain cache + spill bookkeeping
// ---------------------------------------------------------------------------
std::shared_ptr<vgen::LevelChunk> VgenSource::acquireTerrain(int cx, int cz) {
        // Terrain builds are context-free and deterministic, so the cache
        // coordinates concurrent acquires of the same chunk: one worker
        // builds, the others wait for the finished result instead of
        // racing and throwing the loser's full build away.
        const int64_t key = vgenKey(cx, cz);
        return mTerrainCache.acquire((uint64_t)key,
                                     [this, cx, cz]() -> std::shared_ptr<vgen::LevelChunk> {
                auto& td = threadData();
                auto lc = std::make_shared<vgen::LevelChunk>(mLevel, mDimension, ChunkPos(cx, cz));
                performance::ScopedStage terrainTimer(performance::Stage::TerrainBuild);
                generateTerrainInto(*lc, td);
                return lc;
        });
}

void VgenSource::commitNeighborWrite(int cx, int cz, uint32_t index, uint8_t id, uint8_t data) {
        if (mNeighborSink) {
                mNeighborSink->commitNeighborWrite(cx, cz, index, id, data);
                return;
        }
        // No live-chunk sink wired (offline tools): fall back to the plain
        // spill queue, which still serves later populations.
        queueSpill(cx, cz, index, id, data);
}

void VgenSource::commitNeighborWriteBatch(int cx, int cz,
                                          const std::vector<NeighborWrite>& writes) {
        if (writes.empty())
                return;
        if (mNeighborSink) {
                mNeighborSink->commitNeighborWriteBatch(cx, cz, writes);
                return;
        }
        // No live-chunk sink wired (offline tools): park the batch as
        // ordered spills, one queue-lock pass.
        queueSpillBatch(cx, cz, writes);
}

void VgenSource::queueSpill(int cx, int cz, uint32_t index, uint8_t id, uint8_t data) {
        std::lock_guard<std::mutex> l(mSpillMutex);
        mSpill[vgenKey(cx, cz)].push_back({index, id, data, tPopulateRank});
}

void VgenSource::queueSpillBatch(int cx, int cz,
                                 const std::vector<NeighborWrite>& writes) {
        if (writes.empty())
                return;
        std::lock_guard<std::mutex> l(mSpillMutex);
        std::vector<SpillEntry>& list = mSpill[vgenKey(cx, cz)];
        list.reserve(list.size() + writes.size());
        for (const NeighborWrite& w : writes)
                list.push_back({w.index, w.id, w.data, tPopulateRank});
}

void VgenSource::drainSpills(int cx, int cz, mcp_chunk_t* chunk) {
        std::vector<SpillEntry> pending;
        {
                std::lock_guard<std::mutex> l(mSpillMutex);
                auto it = mSpill.find(vgenKey(cx, cz));
                if (it == mSpill.end())
                        return;
                pending = std::move(it->second);
                mSpill.erase(it);
        }
        if (!chunk)
                return;
        // Reference (vanilla chunk) order: stable sort keeps each source's
        // own write sequence intact while ordering sources by rank.
        std::stable_sort(pending.begin(), pending.end(),
                         [](const SpillEntry& a, const SpillEntry& b) {
                                 return a.srcRank < b.srcRank;
                         });
        for (const SpillEntry& e : pending) {
                uint32_t y = e.index % 128;
                uint32_t rest = e.index / 128;
                uint32_t z = rest % 16;
                uint32_t x = rest / 16;
                mcp_chunk_set_block_full(chunk, (int)x, (int)y, (int)z, e.id, e.data);
        }
}

void VgenSource::commitNeighborTile(int cx, int cz, const std::vector<uint8_t>& blob) {
        if (mNeighborSink) {
                mNeighborSink->commitNeighborTile(cx, cz, blob);
                return;
        }
        // No live-chunk sink wired (offline tools): park beside the block
        // spills and replay at the owning chunk's populate.
        std::lock_guard<std::mutex> l(mSpillMutex);
        mPendingTiles[vgenKey(cx, cz)].push_back(blob);
}

void VgenSource::applySpill(vgen::LevelChunk& center, int cx, int cz) {
        {
                std::lock_guard<std::mutex> l(mSpillMutex);
                // Tile blobs parked while this chunk was not populating yet
                // (structure chests spilled into it): replay them onto the
                // virtual center so the flush at the end of populate puts
                // them into the real chunk's tile_entities together with
                // the block spills.
                auto tiles = mPendingTiles.find(vgenKey(cx, cz));
                if (tiles != mPendingTiles.end()) {
                        for (auto& blob : tiles->second)
                                center.addPendingTile(std::move(blob));
                        mPendingTiles.erase(tiles);
                }
        }
        std::vector<SpillEntry> qualifying;
        {
                std::lock_guard<std::mutex> l(mSpillMutex);
                auto it = mSpill.find(vgenKey(cx, cz));
                if (it != mSpill.end()) {
                        // Replay exactly the writes the vanilla chunk order
                        // would have landed before this populate: sources
                        // ranked below this chunk. Later-ranked sources that
                        // already populated (the scheduler ran them ahead)
                        // stay parked — the install-time drainSpills applies
                        // them in reference order, which is exactly the
                        // vanilla "write onto an already-populated chunk"
                        // case. Without the filter the replayed subset would
                        // depend on worker timing (measured: digests changed
                        // run to run under threads=4).
                        std::vector<SpillEntry>& all = it->second;
                        const size_t keep = std::stable_partition(
                                                all.begin(), all.end(),
                                                [this](const SpillEntry& e) {
                                                        return e.srcRank < tPopulateRank;
                                                })
                                            - all.begin();
                        qualifying.assign(std::make_move_iterator(all.begin()),
                                          std::make_move_iterator(all.begin() + keep));
                        all.erase(all.begin(), all.begin() + keep);
                        if (all.empty())
                                mSpill.erase(it);
                }
        }
        // Stable sort keeps each source's own write sequence while ordering
        // sources by reference rank (arrival order across workers is racy).
        std::stable_sort(qualifying.begin(), qualifying.end(),
                         [](const SpillEntry& a, const SpillEntry& b) {
                                 return a.srcRank < b.srcRank;
                         });
        for (const SpillEntry& e : qualifying) {
                uint32_t y = e.index % 128;
                uint32_t rest = e.index / 128;
                uint32_t z = rest % 16;
                uint32_t x = rest / 16;
                vgen::ChunkBlockPos p((uint8_t)x, (vgen::Height)y, (uint8_t)z);
                center.setBlock(p, vgen::BlockID(e.id));
                center.setData(p, e.data);
        }
}

// ---------------------------------------------------------------------------
// Chunk sink plumbing
// ---------------------------------------------------------------------------
// True when every block id of one 16-high section of the virtual volume
// is air. The virtual layout is y-contiguous per column (stride 128), so
// a section is 256 runs of 16 bytes.
static bool sectionAllAir(const LevelChunk& lc, int sec) {
        const int y0 = sec * 16;
        for (int col = 0; col < 256; ++col) {
                const vgen::BlockID* run = lc.mBlocks + y0 + col * 128;
                for (int y = 0; y < 16; ++y) {
                        if (run[y].value != 0)
                                return false;
                }
        }
        return true;
}

// Virtual volume <-> sink section transposition.
//
// The two layouts are transposes of each other:
//   virtual: vidx = y + z*128 + x*2048            (y is the contiguous axis)
//   section: sidx = x | z<<4 | y<<8               (x is the contiguous axis)
//   data nibbles pack pairs along the same axes (NibblePair is one packed
//   byte: .first = even vidx / low nibble, .second = odd vidx / high).
//
// The walk below keeps the DESTINATION contiguous in the inner loop (the
// source volume is at most 48 KB and stays cache-resident, so the strided
// gather side is the cheap one) and hoists every index computation into
// pointer strides computed once per row. Output bytes are identical to a
// per-cell walk by construction: each destination byte is written exactly
// once with the same low/high nibble assignment the per-cell rule produces
// (low = even vidx = even x), and both loops cover every destination byte.

// Copies one section's worth of block ids from the virtual volume into the
// sink section (4096 bytes). Source element for (yl, z, x):
//   mBlocks[y0 + yl + z*128 + x*2048] -> blocks[yl<<8 | z<<4 | x].
static inline void transposeBlocksIntoSection(const vgen::LevelChunk& src,
                                              mcp_chunk_section_t* s, int y0) {
        uint8_t* out = s->blocks;
        const vgen::BlockID* base = src.mBlocks + y0;
        for (int yl = 0; yl < 16; ++yl) {
                uint8_t* row = out + (yl << 8);
                const vgen::BlockID* rowIn = base + yl;
                for (int z = 0; z < 16; ++z) {
                        uint8_t* cell = row + (z << 4);
                        const vgen::BlockID* col = rowIn + (size_t)z * 128;
                        for (int x = 0; x < 16; ++x, col += 2048)
                                cell[x] = col->value;
                }
        }
}

// Copies one section's worth of data nibbles from the virtual volume into
// the sink section (2048 packed bytes). y0 (= sec*16) is always even, so a
// virtual pair byte always holds the values of the two adjacent y samples
// of one yl pair (low = even yl, high = odd yl): one pass over the source
// bytes fills both destination rows at once. Destination byte for
// (yl, z, x/2) belongs exclusively to that (x pair, z) column, so bytes
// are written whole instead of read-modify-write.
static inline void transposeDataIntoSection(const vgen::LevelChunk& src,
                                            mcp_chunk_section_t* s, int y0) {
        if (!s->data)
                return;
        uint8_t* out = s->data;
        const uint8_t* in = reinterpret_cast<const uint8_t*>(src.mData) + (y0 >> 1);
        for (int j = 0; j < 8; ++j) { // yl pair = 2j (even row), 2j+1 (odd row)
                uint8_t* rowEven = out + ((2 * j) << 7);
                uint8_t* rowOdd = rowEven + 128;
                const uint8_t* srcRow = in + j;
                for (int z = 0; z < 16; ++z) {
                        const uint8_t* col = srcRow + (size_t)z * 64;
                        uint8_t* cellEven = rowEven + (z << 3);
                        uint8_t* cellOdd = rowOdd + (z << 3);
                        for (int k = 0; k < 8; ++k) {
                                const uint8_t b0 = col[(size_t)(2 * k) * 1024];
                                const uint8_t b1 = col[(size_t)(2 * k + 1) * 1024];
                                cellEven[k] = (uint8_t)((b0 & 0x0F) | ((b1 & 0x0F) << 4));
                                cellOdd[k] = (uint8_t)((b0 >> 4) | ((b1 >> 4) << 4));
                        }
                }
        }
}

// Copies one section's worth of block ids from the sink section into the
// virtual volume (4096 bytes). Per column the 16 y values are contiguous
// on the virtual side.
static inline void transposeBlocksFromSection(const mcp_chunk_section_t* s,
                                              vgen::LevelChunk& dst, int y0) {
        const uint8_t* in = s->blocks;
        vgen::BlockID* out = dst.mBlocks + y0;
        for (int x = 0; x < 16; ++x, in += 1) {
                vgen::BlockID* col = out + (size_t)x * 2048;
                for (int z = 0; z < 16; ++z, col += 128) {
                        const uint8_t* row = in + ((z) << 4);
                        for (int yl = 0; yl < 16; ++yl)
                                col[yl] = vgen::BlockID(row[yl << 8]);
                }
        }
}

// Copies one section's worth of data nibbles from the sink section into
// the virtual volume (2048 packed bytes). The source nibble side follows
// the column's x parity (constant per column, hoisted); the destination
// pair byte for (x, z, yl pair j) belongs exclusively to that column and
// is written whole as val(yl=2j) | val(yl=2j+1) << 4.
static inline void transposeDataFromSection(const mcp_chunk_section_t* s,
                                            vgen::LevelChunk& dst, int y0) {
        if (!s->data)
                return;
        const uint8_t* in = s->data;
        uint8_t* out = reinterpret_cast<uint8_t*>(dst.mData) + (y0 >> 1);
        for (int x = 0; x < 16; ++x) {
                const int shift = (x & 1) * 4;
                uint8_t* col = out + (size_t)x * 1024;
                for (int z = 0; z < 16; ++z) {
                        const uint8_t* cell = in + (size_t)(x >> 1) + ((size_t)z << 3);
                        for (int j = 0; j < 8; ++j) {
                                const uint8_t b0 =
                                    (uint8_t)((cell[(size_t)j << 8] >> shift) & 0x0F);
                                const uint8_t b1 =
                                    (uint8_t)((cell[((size_t)j << 8) + 128] >> shift) & 0x0F);
                                col[j + (size_t)z * 64] = (uint8_t)(b0 | (b1 << 4));
                        }
                }
        }
}

void VgenSource::copyVirtualToSink(const LevelChunk& src, mcp_chunk_t* dst) {
        performance::ScopedStage copyTimer(performance::Stage::CopyOut);
        // 0.15 worlds are LEVEL_GEN_HEIGHT (128) blocks tall: the vanilla
        // generator only fills y 0..127, and the virtual LevelChunk is a
        // 16x128x16 volume (stride 128). Copying sections 8..15 would read
        // past each column into the next one's data (aliasing garbage).
        for (int sec = 0; sec < vgen::LEVEL_GEN_HEIGHT / 16; ++sec) {
                mcp_chunk_section_t* s = mcp_chunk_get_section(dst, (uint8_t)sec);
                if (!s && sectionAllAir(src, sec)) {
                        // All air in the virtual volume and nothing
                        // allocated in the sink: writing would only
                        // allocate the section to fill it with the zeros
                        // it already reads as. Skip the alloc + 8k writes.
                        continue;
                }
                s = mcp_chunk_get_or_alloc_section(dst, (uint8_t)sec);
                if (!s)
                        continue;
                transposeBlocksIntoSection(src, s, sec * 16);
                transposeDataIntoSection(src, s, sec * 16);
        }
        mcp_chunk_recompute_section_flags(dst);
        if (!dst->biomes)
                dst->biomes = (uint8_t*)malloc(256);
        for (int i = 0; i < 256; ++i) {
                vgen::Biome* b = src.mBiomes[i];
                dst->biomes[i] = (uint8_t)(b ? b->mId : 1);
        }
}

void VgenSource::copySinkToVirtual(const mcp_chunk_t* src, LevelChunk& dst) {
        performance::ScopedStage copyTimer(performance::Stage::CopyIn);
        memset(dst.mBlocks, 0, sizeof(dst.mBlocks));
        memset(dst.mData, 0, sizeof(dst.mData));
        // Mirror of copyVirtualToSink: 0.15 chunks are 128 blocks tall, so
        // only sections 0..7 map onto the virtual 128-high volume.
        for (int sec = 0; sec < vgen::LEVEL_GEN_HEIGHT / 16; ++sec) {
                const mcp_chunk_section_t* s = mcp_chunk_get_section(const_cast<mcp_chunk_t*>(src), (uint8_t)sec);
                if (!s || !s->blocks)
                        continue;
                transposeBlocksFromSection(s, dst, sec * 16);
                transposeDataFromSection(s, dst, sec * 16);
        }
        if (src->biomes) {
                for (int i = 0; i < 256; ++i) {
                        vgen::Biome* b = vgen::Biome::getBiome((int)src->biomes[i], vgen::Biome::DEFAULT);
                        dst.mBiomes[i] = b;
                }
        } else {
                vgen::Biome* def = vgen::Biome::getBiome(1, vgen::Biome::DEFAULT);
                for (int i = 0; i < 256; ++i)
                        dst.mBiomes[i] = def;
        }
        dst.recalcHeightmap();
}

// ---------------------------------------------------------------------------
// Generator interface
// ---------------------------------------------------------------------------
void VgenSource::generate(GenerationContext& ctx) {
        mcp_chunk_t* sink = ctx.chunk;
        if (!sink)
                return;

        std::shared_ptr<vgen::LevelChunk> tc = acquireTerrain(ctx.chunk_x, ctx.chunk_z);
        copyVirtualToSink(*tc, sink);
}

void VgenSource::populate(GenerationContext& ctx) {
        performance::ScopedStage populateTimer(performance::Stage::Populate);
        mcp_chunk_t* sink = ctx.chunk;
        if (!sink)
                return;
        const int cx = ctx.chunk_x;
        const int cz = ctx.chunk_z;
        // Tag every spill this populate queues with its reference-order
        // rank (see queueSpill / applySpill / PopulateGate.h).
        tPopulateRank = vgen::populateRank(cx, cz);

        // Expose the plains reference table for this populate: the 1-in-10
        // forest-grass branch inside BiomeDecorator::decorate reads it
        // (vanilla's shared-decorator carry-over in reference order). RAII
        // restore — populate has early returns.
        const vgen::PlainsRefGuard plainsRefGuard(mPlainsRef);

        // center working copy of the real chunk
        LevelChunk center(mLevel, mDimension, ChunkPos(cx, cz));
        copySinkToVirtual(sink, center);

        // replay cross-chunk feature writes recorded by earlier populations
        applySpill(center, cx, cz);

        vgen::BlockSource source(*this, center);

        auto& td = threadData();
        vgen::Random& random = td.random;
        const int xo = cx * 16;
        const int zo = cz * 16;
        BlockPos origin(xo, 0, zo);

        // Ensure that the seed is consistent for lake placement.
        random.setSeed((vgen::RandomSeed)(uint64_t)mSeed);
        int xScale = random.nextInt() / 2 * 2 + 1;
        int zScale = random.nextInt() / 2 * 2 + 1;
        random.setSeed((vgen::RandomSeed)(uint64_t)(((cx * xScale) + (cz * zScale)) ^ mSeed));

        vgen::Biome& biome = source.getBiome(center.getMax());

        // water lakes
        bool hasLake = false;
        {
                performance::ScopedStage lakesTimer(performance::Stage::Lakes);
                if (biome != vgen::Biome::desert && biome != vgen::Biome::desertHills) {
                        if (random.nextInt(4) == 0) {
                                int x = random.nextInt(3, 12);
                                int y = random.nextInt(vgen::LEVEL_GEN_HEIGHT);
                                int z = random.nextInt(3, 12);
                                BlockPos featurePlacement = origin.offset(x, y, z);
                                vgen::LakeFeature lakeFeature(Block::mStillWater->mID);
                                lakeFeature.place(source, featurePlacement, random);
                                hasLake = true;
                        }
                }

                // lava lakes
                if (!hasLake && random.nextInt(8) == 0) {
                        int x = random.nextInt(3, 12);
                        int yparam = random.nextInt(vgen::LEVEL_GEN_HEIGHT - 8) + 8;
                        int y = random.nextInt(yparam);
                        int z = random.nextInt(3, 12);
                        if (y >= 60 && (y < 64 || random.nextInt(10) == 0)) {
                                BlockPos featurePlacement = origin.offset(x, y, z);
                                vgen::LakeFeature lakeFeature(Block::mStillLava->mID);
                                lakeFeature.place(source, featurePlacement, random);
                        }
                }
        }

        // structures (0.15 set: village, mineshaft, scattered temples)
        {
                performance::ScopedStage structuresTimer(performance::Stage::Structures);
                mVillageFeature.apply(center, mDimension, random);
                mMineshaftFeature.apply(center, mDimension, random);
                mScatteredFeature.apply(center, mDimension, random);

                random.setSeed((vgen::RandomSeed)(uint64_t)mSeed);
                xScale = random.nextInt() / 2 * 2 + 1;
                zScale = random.nextInt() / 2 * 2 + 1;
                random.setSeed((vgen::RandomSeed)(uint64_t)(((cx * xScale) + (cz * zScale)) ^ mSeed));
                mVillageFeature.postProcess(&source, random, cx, cz);

                mMineshaftFeature.postProcess(&source, random, cx, cz);
                mScatteredFeature.postProcess(&source, random, cx, cz);
        }

        // monster rooms (dungeons)

        {
                performance::ScopedStage dungeonsTimer(performance::Stage::Dungeons);
                for (auto i : vgen::range(8)) {
                        UNUSED_VARIABLE(i);
                        int x = xo + random.nextInt(16) + 8;
                        int y = random.nextInt(vgen::LEVEL_GEN_HEIGHT);
                        int z = zo + random.nextInt(16) + 8;
                        mMonsterRoomFeature.place(source, BlockPos(x, y, z), random);
                }
        }

        // freeze tops (ice on cold-biome water)

        {
                performance::ScopedStage freezeTimer(performance::Stage::Freeze);
                for (auto x : vgen::range(16)) {
                        for (auto z : vgen::range(16)) {
                                const BlockPos topPos = source.getTopRainBlockPos(origin.offset(x, 0, z));
                                const BlockPos belowPos = topPos.below();
                                if (source.shouldFreezeIgnoreNeighbors(belowPos)) {
                                        source.setBlockAndData(belowPos, Block::mIce->mID, Block::UPDATE_CLIENTS);
                                }
                        }
                }
        }

        // biome decoration (trees, grass, flowers, ores, ...)

        {
                performance::ScopedStage decorateTimer(performance::Stage::Decorate);
                random.setSeed((vgen::RandomSeed)(uint64_t)(((cx * xScale) + (cz * zScale)) ^ mSeed));
                biome.decorate(&source, random, center.getMin(), false, FLT_MAX);
        }

        // snow cover (0.15 seasons postProcess equivalent)
        {
                performance::ScopedStage snowTimer(performance::Stage::Snow);
                snowPass(source, center);
        }

        // write the populated center back into the sink chunk
        copyVirtualToSink(center, sink);

        // flush the tiles queued during this populate (structure chests
        // placed in the center or spilled here by earlier populations)
        // into the real chunk's tile_entities — the blob store the save
        // path persists and World::ensureTilesLoaded hydrates from.
        //
        // Block↔tile invariant at the generation seam: a tile compound is
        // only flushed when its block still stands. Later passes of the
        // SAME populate (a second dungeon attempt's interior clear, an
        // ore blob, a lake refill) legitimately destroy an earlier
        // feature's chest block without touching its queued tile — the
        // vanilla pairing destroys the block actor with the block, so a
        // blob that outlives its block is dropped here rather than
        // persisted. A tile compound whose id has no block counterpart
        // (or that lost its identity header) is dropped too: the client
        // cannot bind its actor anywhere.
        for (const auto& blob : center.mPendingTiles) {
                std::string tileId;
                int32_t bx = 0, by = 0, bz = 0;
                if (!cursestone::tile::parseTileBlobHeader(blob.data(), blob.size(), tileId,
                                                           bx, by, bz))
                        continue;
                const uint8_t expected = cursestone::tile::blockIdForTileId(tileId);
                if (expected == 0 || by < 0 || by >= vgen::LEVEL_GEN_HEIGHT)
                        continue;
                const vgen::BlockID at = center.getBlock(
                    vgen::ChunkBlockPos((uint8_t)(bx & 15), (vgen::Height)by, (uint8_t)(bz & 15)));
                if ((uint8_t)at.value != expected)
                        continue;
                mcp_chunk_add_tile_entity(sink, blob.data(), blob.size());
        }
}

// ---------------------------------------------------------------------------
// Deterministic populate ordering (vgen/PopulateGate.h)
// ---------------------------------------------------------------------------
void VgenSource::preparePopulateDeps(int32_t cx, int32_t cz) {
        // Runs on the generate task: PURE dependency discovery. For every
        // feature cell in range, probe the verdict and — for a hit — take
        // the bounding box straight from a throwaway start, recording every
        // chunk it touches. This must not go through the shared
        // cachedStructures map: whether a start already exists there
        // depends on which neighbours have generated so far, and a start
        // created BETWEEN two prepares gave the earlier chunk a dependency
        // set that missed it (the CI radius-4 matrix caught the resulting
        // digest mismatch). The probe replicates addFeature's per-cell RNG
        // shape and memoizes verdicts, so verdicts and start content stay
        // bit-identical to the populate-time pass.
        std::vector<std::pair<int32_t, int32_t>> deps;
        mVillageFeature.probeWindowDeps(mDimension, cx, cz, deps);
        mMineshaftFeature.probeWindowDeps(mDimension, cx, cz, deps);
        mScatteredFeature.probeWindowDeps(mDimension, cx, cz, deps);

        std::lock_guard<std::mutex> lk(mDepMutex);
        mPopulateDeps[vgenKey(cx, cz)] = std::move(deps);
}

void VgenSource::populateRegister(int32_t cx, int32_t cz) {
        mPopulateGate.registerSlot(vgenKey(cx, cz));
        // Record this chunk's plains decorator retune if it is a plains
        // chunk. The retune is a pure function of the coordinates (the
        // biome-info noise is seed-independent), so the table is fully
        // determined at register time and every 1-in-10 forest-grass read
        // returns the same value on every worker and every run — vanilla's
        // shared-decorator carry-over, reproduced in reference order
        // (vgen/PopulateGate.h PlainsRefTable). Sample the same block
        // populate's biome choice samples (center.getMax()).
        vgen::Biome* b =
            mBiomeSource.getBiome(cx * 16 + 15, cz * 16 + 15);
        if (b == vgen::Biome::plains.get()) {
                mPlainsRef.note(
                    vgen::populateRank(cx, cz),
                    static_cast<vgen::PlainsBiome*>(b)->referenceGrassCount(cx, cz));
        }
}

bool VgenSource::populateTryEnter(int32_t cx, int32_t cz) {
        const uint64_t myRank = vgen::populateRank(cx, cz);
        std::vector<uint64_t> deps;
        deps.reserve(48);
        // Feature spills: the 3x3 neighbourhood. A lower-ranked neighbour
        // still populating may still write into this chunk; its spill must
        // be parked before this populate replays them or the replay subset
        // depends on worker timing.
        for (int dx = -1; dx <= 1; ++dx) {
                for (int dz = -1; dz <= 1; ++dz) {
                        if (dx == 0 && dz == 0)
                                continue;
                        const int nx = cx + dx;
                        const int nz = cz + dz;
                        if (vgen::populateRank(nx, nz) < myRank)
                                deps.push_back(vgenKey(nx, nz));
                }
        }
        // Structure windows: chunks sharing a start with this window (the
        // chunk itself claims its own window — never a dependency of
        // itself, or the gate would never open).
        {
                std::lock_guard<std::mutex> lk(mDepMutex);
                auto it = mPopulateDeps.find(vgenKey(cx, cz));
                if (it != mPopulateDeps.end()) {
                        for (const auto& n : it->second) {
                                if (n.first == cx && n.second == cz)
                                        continue;
                                if (vgen::populateRank(n.first, n.second) < myRank)
                                        deps.push_back(vgenKey(n.first, n.second));
                        }
                }
        }
        const bool ok = mPopulateGate.tryEnter(vgenKey(cx, cz), deps);
        return ok;
}

void VgenSource::discardPopulateState(int32_t cx, int32_t cz) {
        std::lock_guard<std::mutex> lk(mSpillMutex);
        mSpill.erase(vgenKey(cx, cz));
        mPendingTiles.erase(vgenKey(cx, cz));
}

void VgenSource::populateMarkDone(int32_t cx, int32_t cz) {
        {
                std::lock_guard<std::mutex> lk(mDepMutex);
                mPopulateDeps.erase(vgenKey(cx, cz));
        }
        mPopulateGate.markDone(vgenKey(cx, cz));
}

// ---------------------------------------------------------------------------
// Population passes
// ---------------------------------------------------------------------------
void VgenSource::snowPass(vgen::BlockSource& source, LevelChunk& center) {
        center.recalcHeightmap();

        static vgen::PerlinSimplexNoise snowNoise((vgen::RandomSeed)89328u, 5);
        const float noiseMin = -26.0f;
        const float noiseMax = 26.0f;

        for (int x = 0; x < 16; ++x) {
                for (int z = 0; z < 16; ++z) {
                        BlockPos tpos = center.getTopRainBlockPos(vgen::ChunkBlockPos((uint8_t)x, 0, (uint8_t)z));
                        if (tpos.y < 0 || tpos.y > 127)
                                continue;
                        vgen::Biome* b = center.getBiome(vgen::ChunkBlockPos((uint8_t)x, 0, (uint8_t)z));
                        if (!b || !b->canHaveSnowfall())
                                continue;

                        vgen::BlockID at = source.getBlockID(tpos);
                        if (at != vgen::BlockID::AIR)
                                continue; // already snow / occupied
                        vgen::BlockID below = source.getBlockID(tpos.below());
                        if (below == 0 || below == Block::mStillWater->mID || below == Block::mFlowingWater->mID)
                                continue;

                        float val = snowNoise.getValue((vgen::Vec3)(vgen::Vec3((float)tpos.x, (float)tpos.y, (float)tpos.z)));
                        float f = (val - noiseMin) / (noiseMax - noiseMin) - 0.17f;
                        int snowLevel = (int)ceilf(f * (float)b->getMinSnowLayers());
                        if (snowLevel < 1)
                                snowLevel = 1;

                        // neighbor columns higher than this one pile up more snow
                        for (int face = 2; face <= 5; ++face) {
                                BlockPos n = tpos.offset(vgen::Facing::DIRECTION[face].x, 0,
                                                         vgen::Facing::DIRECTION[face].z);
                                int h = source.getTopRainBlockPos(n).y;
                                if (h > tpos.y) {
                                        snowLevel++;
                                } else if (h < tpos.y && snowLevel > 1) {
                                        snowLevel--;
                                }
                        }

                        if (snowLevel > b->getMaxSnowLayers())
                                snowLevel = b->getMaxSnowLayers();
                        if (snowLevel > 8)
                                snowLevel = 8;
                        // 0.15 snow layer: data 0..7 (data 7 = a full block)
                        source.setBlockAndData(tpos, Block::mSnow->mID, (vgen::DataID)(snowLevel - 1), Block::UPDATE_CLIENTS);
                }
        }
}

} // namespace cursestone::world::generator
