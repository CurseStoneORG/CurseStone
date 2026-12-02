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

#include "vgen/Random.h"
// mNoiseLevels is a vector of ImprovedNoise by value: MSVC instantiates the
// vector's members as soon as the class is complete and refuses an incomplete
// element type (C2036), so the definition has to be here and not just a
// forward declaration.
#include "vgen/synth/ImprovedNoise.h"

namespace vgen {

class CS_API Vec2;
class CS_API Vec3;

class CS_API PerlinNoise {
public:

	PerlinNoise(int levels);
	PerlinNoise(RandomSeed seed, int levels, int minLevel = 0);
	PerlinNoise(Random& random, int levels, int minLevel = 0);
	~PerlinNoise();

	float getValue(const Vec3& pos) const;

	void getRegion(float* buffer, const Vec3& pos, int xSize, int ySize, int zSize, const Vec3& scale) const;
	void getRegion(float* buffer, const Vec2& pos, int xSize, int zSize, const Vec2& scale, float pow) const;

	int hashCode() const;

private:

	void _init(Random& random);

	const int mLevels;
	const int mMinLevel;

	std::vector<ImprovedNoise> mNoiseLevels;
};

} // namespace vgen

