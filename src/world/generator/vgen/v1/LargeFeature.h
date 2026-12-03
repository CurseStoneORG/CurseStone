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

#include "vgen/Random.h"

namespace vgen {

class CS_API Random;
class CS_API Level;
class CS_API ChunkSource;
class CS_API BiomeSource;
class CS_API LevelChunk;
class CS_API Dimension;

class CS_API LargeFeature {
public:

	LargeFeature();
	virtual ~LargeFeature();

	virtual void apply(LevelChunk& lc, Dimension& dimension, Random& random);

protected:

	virtual void addFeature(LevelChunk& lc, Dimension& generator, Random& random, int x, int z ) = 0;

	int radius;
	//Level* level;
};

} // namespace vgen

