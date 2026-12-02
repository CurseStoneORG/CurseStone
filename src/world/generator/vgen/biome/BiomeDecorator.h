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

#include "vgen/Vanilla.h"
#include "vgen/synth/PerlinSimplexNoise.h"

namespace vgen {

class CS_API Feature;
class CS_API BlockSource;
class CS_API LevelChunk;
class CS_API Random;
class CS_API Biome;
class CS_API BlockPos;

class CS_API FlowerFeature;
typedef std::unique_ptr<FlowerFeature> FlowerFeaturePtr;
class CS_API DoublePlantFeature;
typedef std::unique_ptr<DoublePlantFeature> DoublePlantFeaturePtr;

class CS_API BiomeDecorator {
public:

	static char gaussianKernel[5][5];
	BiomeDecorator();

	virtual void decorate(BlockSource* source, Random& random, Biome* biome, const BlockPos& origin, bool legacy, float limit);

	virtual void decorateOres(BlockSource* source, Random& random, const BlockPos& origin);
	void decorateDepthSpan(BlockSource* levelChunk, Random& random, const BlockPos& origin, int count, FeaturePtr& feature, int y0, int y1);
	void decorateDepthAverage(BlockSource* levelChunk, Random& random, const BlockPos& origin, int count, FeaturePtr& feature, int yMid, int ySpan);
	
public:

	virtual ~BiomeDecorator();

	static const float SNOW_CUTOFF;
	static const float SNOW_SCALE;
	FeaturePtr clayFeature;
	FeaturePtr sandFeature;
	FeaturePtr gravelFeature;
	FeaturePtr dirtOreFeature;
	FeaturePtr gravelOreFeature;
	FeaturePtr graniteFeature;
	FeaturePtr dioriteFeature;
	FeaturePtr andesiteFeature;
	FeaturePtr coalOreFeature;
	FeaturePtr ironOreFeature;
	FeaturePtr goldOreFeature;
	FeaturePtr redStoneOreFeature;
	FeaturePtr diamondOreFeature;
	FeaturePtr lapisOreFeature;
	FlowerFeaturePtr flowerFeature;
	FeaturePtr brownMushroomFeature;
	FeaturePtr redMushroomFeature;
	FeaturePtr hugeMushroomFeature;
	FeaturePtr reedsFeature;
	FeaturePtr cactusFeature;
	FeaturePtr waterlilyFeature;
	FeaturePtr pumpkinFeature;
	FeaturePtr lavaSpringFeature;
	FeaturePtr waterSpringFeature;
	FeaturePtr deadBushFeature;
	FeaturePtr desertWellFeature;
	FeaturePtr oakFeature;
	FeaturePtr spruceTreeFeature;
	FeaturePtr birchFeature;
	FeaturePtr roofTreeFeature;
	DoublePlantFeaturePtr doublePlantFeature;

	FeaturePtr pineTreeFeature;

	FeaturePtr megaPineTreeFeature;
	FeaturePtr megaSpruceTreeFeature;

	FeaturePtr tallGrassFeature;
	FeaturePtr fernFeature;
	FeaturePtr fancyTreeFeature;
	FeaturePtr forestRockFeature;
	FeaturePtr swampTreeFeature;

	FeaturePtr iceSpikeFeature;
	FeaturePtr icePatchFeature;
	FeaturePtr jungleBushFeature;

	FeaturePtr jungleTreeFeature;
	FeaturePtr megaJungleTreeFeature;

	FeaturePtr melonFeature;
	FeaturePtr vinesFeature;

	FeaturePtr savannaTreeFeature;
	FeaturePtr superBirchFeature;
	FeaturePtr iceSpideFeature;

	int waterlilyCount = 0;
	float treeCount  = 0;
	int flowerCount = 2;
	int grassCount = 1;
	int deadBushCount = 0;
	int mushroomCount = 0;
	int reedsCount = 0;
	int cactusCount = 0;
	int gravelCount = 1;
	int sandCount = 3;
	int clayCount = 1;
	int hugeMushrooms = 0;
	bool liquids = true;

public:

	// Counters + feature handles, shared (the handles) and per-populate
	// (the counts): Biome::decorate runs the per-chunk pass on a
	// thread-local clone so same-biome workers never race the counts.
	void copyTunableStateFrom(const BiomeDecorator& other) {
		waterlilyCount = other.waterlilyCount;
		treeCount = other.treeCount;
		flowerCount = other.flowerCount;
		grassCount = other.grassCount;
		deadBushCount = other.deadBushCount;
		mushroomCount = other.mushroomCount;
		reedsCount = other.reedsCount;
		cactusCount = other.cactusCount;
		gravelCount = other.gravelCount;
		sandCount = other.sandCount;
		clayCount = other.clayCount;
		hugeMushrooms = other.hugeMushrooms;
		liquids = other.liquids;
	}

protected:

	int _getRandomHeight(int x, int z, BlockSource* source, Random& random, const BlockPos& origin );
	void _placeFeature(BlockSource* source, const FeaturePtr& feature, const BlockPos& origin, Random& random);

	BlockPos _getRandomSolidPosition(BlockSource* region, const BlockPos& chunkMin, Random& random);
	BlockPos _getRandomSurfacePosition(BlockSource* region, const BlockPos& chunkMin, Random& random);
	BlockPos _getRandomTreePosition(BlockSource* region, const BlockPos& chunkMin, Random& random);

};

} // namespace vgen

