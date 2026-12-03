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

class CS_API AddEdgeLayer : public Layer {
public:

	static const int OFFSET = 1;
	enum class Mode {
		COOL_WARM,
		HEAT_ICE,
		SPECIAL
	};

	AddEdgeLayer(RandomSeed seedMixup, LayerPtr& parent, Mode mode);
	virtual void fillArea(LayerData& layerData, int originX, int originY, int width, int height) override;
	void fillCoolWarm(LayerData& layerData, int originX, int originY, int width, int height);
	void fillHeatIce(LayerData& layerData, int originX, int originY, int width, int height);
	void fillIntroduceSpecial(LayerData& layerData, int originX, int originY, int width, int height);

private:

	const Mode mMode;

};

} // namespace vgen

