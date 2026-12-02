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

class CS_API BiomeEdgeLayer : public Layer {
public:

	BiomeEdgeLayer(RandomSeed seedMixup, LayerPtr& parent, bool generateJungles = true);
	virtual void fillArea(LayerData& layerData, int xo, int yo, int w, int h) override;
	bool checkEdge(LayerData& layerData, int x, int y, int w, int old, int checkFor, int addEdge);
	bool checkEdgeStrict(LayerData& layerData, int x, int y, int w, int old, int checkFor, int addEdge);
	bool isValidTemperatureEdge(int a, int b);

protected:

	const bool mGenerateJungles;
};

} // namespace vgen

