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
#include "Item.h"
#include <cstdint>
namespace cursestone::item {
enum ToolMaterial : int {
    TOOL_WOOD = 0,
    TOOL_GOLD = 1,
    TOOL_STONE = 2,
    TOOL_IRON = 3,
    TOOL_DIAMOND = 4,
};
enum ToolType : int {
    PICKAXE = 0,
    AXE = 1,
    SHOVEL = 2,
    SWORD = 3,
    HOE = 4,
};
class CS_API ItemTool : public Item {
  public:
    ItemTool(uint16_t id, ToolType t, ToolMaterial m) : Item(id), type_(t), material_(m) {
    }
    bool isTool() const override {
        return true;
    }
    int maxStackSize() const override {
        return 1;
    }
    ToolType type() const {
        return type_;
    }
    ToolMaterial material() const {
        return material_;
    }
    /**
     * @brief Returns the melee base damage of this tool.
     *
     * The table follows the reference per-type material values: swords
     * 5/5/6/7/8, axes 4/4/5/6/7, pickaxes 3/3/4/5/6 and shovels 2/2/3/4/5
     * (wooden, golden, stone, iron, diamond); hoes keep the fist default.
     *
     * @return The base attack damage.
     */
    float getAttackDamage() const override {
        static constexpr int kSwordDamage[5] = {5, 5, 6, 7, 8};
        static constexpr int kAxeDamage[5] = {4, 4, 5, 6, 7};
        static constexpr int kPickaxeDamage[5] = {3, 3, 4, 5, 6};
        static constexpr int kShovelDamage[5] = {2, 2, 3, 4, 5};
        switch (type_) {
        case ToolType::SWORD:
            return (float)kSwordDamage[material_];
        case ToolType::AXE:
            return (float)kAxeDamage[material_];
        case ToolType::PICKAXE:
            return (float)kPickaxeDamage[material_];
        case ToolType::SHOVEL:
            return (float)kShovelDamage[material_];
        default:
            return Item::getAttackDamage();
        }
    }
    /**
     * @brief Returns the durability of this tool.
     *
     * The table follows the reference tier values (golden, wooden, stone,
     * iron, diamond).
     *
     * @return Durability points before the tool breaks.
     */
    int maxDurability() const override {
        static constexpr int kDurability[5] = {60, 33, 132, 251, 1562};
        return kDurability[material_];
    }

  private:
    ToolType type_;
    ToolMaterial material_;
};
} // namespace
