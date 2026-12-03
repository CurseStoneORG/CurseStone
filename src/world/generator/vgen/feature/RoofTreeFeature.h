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

#include "vgen/feature/TreeFeature.h"
#include "vgen/Vanilla.h"

namespace vgen {

class CS_API RoofTreeFeature : public TreeFeature {
public:

	RoofTreeFeature(Entity* placer);
	virtual bool place(BlockSource& region, const BlockPos& pos, Random& random) const override;

private:

	void _placeVines(BlockSource& region, const BlockPos& pos, Random& random, bool shouldPlace, int dirx, int dirz) const;
	void _placeVine(BlockSource& region, const BlockPos& pos, Random& random, int direction) const;
	void _placeLeafs(BlockSource& region, const BlockPos& leafPos, const BlockPos& pos, Random& random) const;
	void _placeLeafAt(BlockSource& region, const BlockPos& pos) const;
};

} // namespace vgen

