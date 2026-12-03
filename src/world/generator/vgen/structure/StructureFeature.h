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

#pragma once
#include "cursestone/CsExport.h"

#include <mutex>
#include <unordered_map>
#include <vector>
#include <cstdint>
#include <utility>

#include "vgen/structure/StructureFeatureType.h"
#include "vgen/v1/LargeFeature.h"
#include "vgen/Vanilla.h"
#include "vgen/Vanilla.h"
#include "StructureStart.h"

namespace vgen {

class CS_API Player;
class CS_API BlockSource;
class CS_API LevelChunk;
class CS_API Dimension;

class CS_API StructureFeature : public LargeFeature {

        typedef std::unordered_map<ChunkPos, Unique<StructureStart> > StructureMap;

public:

        StructureFeature()
                : LargeFeature(){

        }

        virtual std::string getFeatureName() = 0;

        bool postProcess(BlockSource* level, Random& random, int chunkX, int chunkZ);

        void postProcessMobsAt(BlockSource* blockSource, int chunkWestBlock, int chunkNorthBlock, Random& random);

        bool isInsideFeature(int cellX, int cellY, int cellZ);
        bool isInsideBoundingFeature(int cellX, int cellY, int cellZ);

        virtual bool getNearestGeneratedFeature(Player& player, BlockPos& pos);


        void probeWindowDeps(Dimension& dimension, int chunkX, int chunkZ,
                             std::vector<std::pair<int32_t, int32_t>>& out);

protected:

        virtual void addFeature(LevelChunk& lc, Dimension& generator, Random& random, int x, int z ) override;

        virtual bool isFeatureChunk(BiomeSource* biomeSource, Random& random, const ChunkPos& lc) = 0;

        virtual Unique<StructureStart> createStructureStart(Dimension& biomeSource, Random& random, const ChunkPos& lc) = 0;
        virtual StructureStart* getStructureAt(int cellX, int cellY, int cellZ);

        virtual std::vector<BlockPos> getGuesstimatedFeaturePositions();

        StructureMap cachedStructures;
        std::mutex cacheMutex;

        // Memoized isFeatureChunk verdicts per source cell. Every populate
        // rescans a (2r+1)^2 cell ring per feature (289 cells for r=8, x3
        // features), re-seeding a Mersenne Twister per cell just to re-derive
        // a verdict the neighbouring populate already computed. The verdict
        // is a pure function of (world seed, cell), so caching it preserves
        // the RNG streams bit-exactly: cells that skip the re-seed never fed
        // anything downstream (the caller re-seeds per cell).
        std::mutex cellMemoMutex;
        std::unordered_map<int64_t, int8_t> cellMemo;
};

} // namespace vgen

