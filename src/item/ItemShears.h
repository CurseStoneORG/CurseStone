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
#include <string>
namespace cursestone::item {
class CS_API ItemShears : public Item {
  public:
    ItemShears() : Item(359) {
    }
    std::string name() const override {
        return "Shears";
    }
    // Shears are a durability tool (the reference's Tool family), so
    // they never stack — same rule the bow now follows.
    int maxStackSize() const override {
        return 1;
    }
    /**
     * @brief Returns the shears durability.
     *
     * The reference Tool value: 239 uses before they break.
     *
     * @return Durability points before the shears break.
     */
    int maxDurability() const override {
        return 239;
    }
};
} // namespace
