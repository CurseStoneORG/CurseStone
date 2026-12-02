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

#include "vgen/feature/Feature.h"

namespace vgen {

enum class EntityType;

class CS_API MonsterRoomFeature : public Feature {

public:

	MonsterRoomFeature();

	virtual ~MonsterRoomFeature() {
	}

	virtual bool place(BlockSource& region, const BlockPos& pos, Random& random) const override;

private:

	EntityType _getRandomEntityId(Random& random) const;
	DataID _getFacingDataId(BlockSource& region, const BlockPos & blockPos, int offsetX, int offsetZ) const;
};

} // namespace vgen

