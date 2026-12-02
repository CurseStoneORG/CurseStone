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

#include "vgen/structure/StructureFeature.h"
#include "vgen/structure/StructureStart.h"

namespace vgen {

class CS_API Dimension;

class CS_API MineshaftFeature : public StructureFeature {

public:

	MineshaftFeature() :
		StructureFeature() {
	}

	virtual ~MineshaftFeature() {
	}

	std::string getFeatureName() override {
		return "Mineshaft";
	}

	bool isFeatureChunk(BiomeSource* biomeSource, Random& random, const ChunkPos& lc) override;

	bool isSurfaceChunk(const ChunkPos& pos);

protected:

	Unique<StructureStart> createStructureStart(Dimension& biomeSource, Random& random, const ChunkPos& lc) override;

};

class CS_API MineshaftStart : public StructureStart {

public:

	MineshaftStart()
		: StructureStart(0, 0){
	}

	MineshaftStart(Dimension& source, Random& random, const ChunkPos& pos);

	void _moveToSurface(Height surface);

	virtual ~MineshaftStart() {
	}

	StructureFeatureType getType() const override {
		return StructureFeatureType::Mineshaft;
	}

private:

};

} // namespace vgen

