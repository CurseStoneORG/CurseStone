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

namespace vgen {

class CS_API Facing {
public:

	enum Name : FacingID {
		DOWN = 0,
		UP = 1,
		NORTH = 2,
		SOUTH = 3,
		WEST = 4,
		EAST = 5,
		MAX = 6,
		NOT_DEFINED = MAX,			
		NUM_CULLING_IDS = 7
	};

	static const Name DIRECTIONS[6];
	static const BlockPos DIRECTION[6];
	static const Vec3 NORMAL[6];
	static const int FACING2D[6];
	static const Name BY2DDATA[4];

	static const std::initializer_list<FacingID> ALL_FACES;
	static const std::array<std::initializer_list<FacingID>, 6> ALL_EXCEPT;
	static const std::array<std::initializer_list<FacingID>, 6> ALL_EXCEPT_AXIS_Y;

	typedef std::initializer_list<FacingID> FacingIDList;


	static const char* toString(FacingID face) {
		if (face == DOWN) {
			return "Down";
		}
		if (face == UP  ) {
			return "Up";
		}
		if (face == NORTH) {
			return "North";
		}
		if (face == SOUTH) {
			return "South";
		}
		if (face == WEST) {
			return "West";
		}
		if (face == EAST) {
			return "East";
		}
		return "Unknown facing";
	}

	static int getRandomFace(Random& random) {
		return random.nextInt(6);
	}

	static int getRandomFaceHorizontal(Random& random) {
		return random.nextInt(4) + 2; //excludes up/down
	}

	static Name from2DDataValue(const int data) {
		return BY2DDATA[std::abs(data % 4)];
	}

	static FacingID getClockWise(FacingID face);
	
	static const FacingID OPPOSITE_FACING[6];
	static const int STEP_X[6];
	static const int STEP_Y[6];
	static const int STEP_Z[6];

	static int getStepX(const FacingID facing) {
		if(facing == WEST) {
			return -1;
		}
		else if(facing == EAST) {
			return 1;
		}
		else{
			return 0;
		}
	}

	static int getStepY(const FacingID facing) {
		if(facing == DOWN) {
			return -1;
		}
		else if(facing == UP) {
			return 1;
		}
		else{
			return 0;
		}
	}

	static int getStepZ(const FacingID facing) {
		if(facing == NORTH) {
			return -1;
		}
		else if(facing == SOUTH) {
			return 1;
		}
		else{
			return 0;
		}
	}

	static bool isHorizontal(const FacingID facing) {
		switch (facing) {
		case NORTH:
		case SOUTH:
		case WEST:
		case EAST:
			return true;
		default:
			return false;
		}
	}

	class Plane {
	public:

		static std::vector<FacingID> HORIZONTAL;
	};

};

} // namespace vgen

