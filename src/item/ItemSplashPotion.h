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
// ItemSplashPotion — throwable splash potion (id 438). The data value
// matches the drinkable potion table; throwing spawns entity type 86.
#pragma once
#include "cursestone/CsExport.h"
#include "Item.h"
#include <string>
namespace cursestone::item {
class CS_API ItemSplashPotion : public Item {
  public:
    ItemSplashPotion() : Item(438) {
    }
    std::string name() const override {
        return "Splash Potion";
    }
    // Bottles never stack.
    int maxStackSize() const override {
        return 1;
    }
};
} // namespace
