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
#include "BlockTransparent.h"
namespace cursestone::block {
class CS_API BlockLiquid : public BlockTransparent {
  public:
    bool isSolid() const override {
        return false;
    }
    bool canBeReplaced() const override {
        return true;
    }
    bool canWalkThrough() const override {
        return true;
    }
    float getHardness() const override {
        return 100.0f;
    }
    float getResistance() const override {
        return 500.0f;
    }
    cursestone::math::AxisAlignedBB getBoundingBox() const override {
        return {0, 0, 0, 1, 0.9f, 1};
    }
    virtual bool isWater() const {
        return false;
    }
    virtual bool isLava() const {
        return false;
    }
};
} // namespace
