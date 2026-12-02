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

#include "vgen/v1/LargeFeature.h"
#include "vgen/Vanilla.h"
#include "vgen/Vanilla.h"
#include "StructureStart.h"
#include "StructurePiece.h"

namespace vgen {

class CS_API ScatteredFeaturePiece : public StructurePiece {
	protected:
		int mWidth, mHeight, mDepth;
		int mHeightPosition = -1;

		ScatteredFeaturePiece(int west, int floor, int north, int width, int height, int depth);

		virtual void addAdditionalSaveData(CompoundTag& tag) const override;
		virtual void readAdditionalSaveData(const CompoundTag& tag) override;

		bool updateAverageGroundHeight(BlockSource *region, const BoundingBox& chunkBB, int offset);
};

class CS_API DesertPyramidPiece : public ScatteredFeaturePiece {
	private: 
		bool mHasPlacedChest[4];

	public:
		DesertPyramidPiece(int west, int north);
		virtual bool postProcess(BlockSource* region, Random& random, const BoundingBox& chunkBB) override;
		StructurePieceType getType() const override {
			return StructurePieceType::DesertPyramid;
		}


	protected:		
		virtual void addAdditionalSaveData(CompoundTag& tag) const override;
		virtual void readAdditionalSaveData(const CompoundTag& tag) override;
};

class CS_API MossStoneSelector : public BlockSelector {
public:
	void next(Random& random, int worldX, int worldY, int worldZ, bool isEdge) override;
};

class CS_API JunglePyramidPiece : public ScatteredFeaturePiece {
private:
	bool mHasPlacedMainChest;
	bool mHasPlacedHiddenChest;
	bool mHasPlacedTrap[2];

public:
	JunglePyramidPiece(int west, int north);
	virtual bool postProcess(BlockSource* region, Random& random, const BoundingBox& chunkBB) override;
	StructurePieceType getType() const override {
		return StructurePieceType::JunglePyramid;
	}


	static MossStoneSelector stoneSelector;

protected:
	virtual void addAdditionalSaveData(CompoundTag& tag) const override;
	virtual void readAdditionalSaveData(const CompoundTag& tag) override;
};

class CS_API SwamplandHut : public ScatteredFeaturePiece {
private:
	bool mSpawnedWitch = false;

public:
	SwamplandHut(int west, int north);
	StructurePieceType getType() const override {
		return StructurePieceType::WitchHut;
	}


protected:
	virtual void addAdditionalSaveData(CompoundTag& tag) const override;
	virtual void readAdditionalSaveData(const CompoundTag& tag) override;
	void placeCauldron(BlockSource* region, Random& random, int x, int y, int z, const BoundingBox& chunkBB);

public:
	virtual bool postProcess(BlockSource* region, Random& random, const BoundingBox& chunkBB) override;
	virtual void postProcessMobsAt(BlockSource* level, Random& random, const BoundingBox& chunkBB) override;
};



} // namespace vgen

