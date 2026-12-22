/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| |   | | | | '__/ __|/ _ \`--. \ __/ _ \| '_ \ / _ \
| \__/\ |_| | |  \__ \  __/\__/ / || (_) | | | |  __/
 \____/\__,_|_|  |___/\___\____/ \__\___/|_| |_|\___|

 * CurseStone | Open Source server Software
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
// ItemFlintSteel.h — port of item/FlintSteel (the reference server)
//
// Implements:
//   - Placing fire on solid blocks (onActivate)
//   - Lighting a Nether portal above an obsidian frame
//     (interior from 2x3 up to 21x21, along the X or Z axis)
//   - Durability loss (2 points per use in survival)
//
// Differences from the original:
//   - onActivate() receives World* + Player* + integer coordinates instead of
//     Block objects with an embedded position.
//   - Portal block insertion uses World::setBlock(x,y,z, portal, meta).
//     BlockPortal (id=90 in MCPE 0.15.x) must be registered in
//     Block::registry().
//   - Durability is stored in the ItemStack's `meta` field (mirrors the reference server
//     Tool::useOn(block, damage=2)).
#pragma once
#include "cursestone/CsExport.h"
#include "Item.h"
#include <string>
#include <cstdint>

namespace cursestone {
class CS_API Player;
namespace world {
class CS_API World;
}
}

namespace cursestone::item {

class CS_API ItemFlintSteel : public Item {
  public:
    ItemFlintSteel() : Item(259) {
    }
    std::string name() const override {
        return "Flint and Steel";
    }

    // Flint & Steel is a tool (takes durability).
    bool isTool() const override {
        return true;
    }
    int maxStackSize() const override {
        return 1;
    }
    /**
     * @brief Returns the flint-and-steel durability.
     *
     * The reference MCPE 0.15.x value: 65 uses before it breaks.
     *
     * @return Durability points before it breaks.
     */
    int maxDurability() const override {
        return 65;
    }

    // Main entry point — call from player::handleBlockPlace()
    // when heldItemId == 259.
    //
    // Mirrors: FlintSteel::onActivate(level, player, block, target, face, ...)
    //
    // Parameters:
    //   level         — active world
    //   player        — player who activated the item
    //   bx,by,bz      — coordinates of the AIR block on the clicked face
    //   tx,ty,tz      — coordinates of the TARGET block (the clicked one)
    //   face          — face of the target (0=below, 1=above, 2-5=sides)
    //
    // returns true when some action was performed (the response is sent to the client).
    static bool onActivate(world::World* world, Player* player, int32_t bx, int32_t by,
                           int32_t bz,                         // block AIR
                           int32_t tx, int32_t ty, int32_t tz, // block target
                           uint8_t face);

  private:
    // applies 2 damage points to the player's held item (survival only).
    // mirrors: useOn(block, 2)
    static void applyDurability(Player* player);
};

} // namespace cursestone::item
