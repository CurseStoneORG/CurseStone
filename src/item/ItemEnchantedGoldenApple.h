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
#include "ItemFood.h"
#include <string>
namespace cursestone::item {
// Edible even at full hunger. Grants strong effects on eat.
class CS_API ItemEnchantedGoldenApple : public ItemFood {
  public:
    ItemEnchantedGoldenApple() : ItemFood(466, 4, 9.6f, true) {
    }
    std::string name() const override {
        return "Enchanted Golden Apple";
    }
    void applyEatEffects(Player& eater, uint8_t meta) const override;
};
} // namespace
