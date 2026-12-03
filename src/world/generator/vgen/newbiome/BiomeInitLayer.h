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

#include "vgen/newbiome/Layer.h"

namespace vgen {

class CS_API Biome;
class CS_API BiomeInitLayer : public Layer {
public:

	static const int NUM_WARM_BIOMES = 6;
	static const int NUM_COLD_BIOMES = 4;
	static const int NUM_ICE_BIOMES = 4;

	BiomeInitLayer(RandomSeed seedMixup, LayerPtr& parent, GeneratorType generator);
	virtual void fillArea(LayerData& layerData, int xo, int yo, int w, int h) override;

private:

	Biome* mWarmBiomes[NUM_WARM_BIOMES];
	std::vector<Biome*> mMediumBiomes;
	Biome* mColdBiomes[NUM_COLD_BIOMES];
	Biome* mIceBiomes[NUM_ICE_BIOMES];
};

} // namespace vgen

