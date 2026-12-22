/*
 _____                     _____ _
/  __ \                   /  ___| |
| |  /\/   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| \__/\ |_| | |  \__ \  __/\__/ / || (_) | | | |  __/
 \____/\__,_|_|  |___/\___\____/ \__\___/|_| |_|\___/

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

// Held-stack durability mechanics: wear application, the vanilla break
// moment (empty slot plus the break sound) and the queries the plugin
// surfaces share. Wear sources (melee hits, block mining, the bow, the
// flint-and-steel) all land here so the break behavior stays identical.
#pragma once
#include "cursestone/CsExport.h"
#include "item/ItemStack.h"

namespace cursestone {
class Player;
namespace item {

/**
 * @brief Rolls the held stack's Unbreaking enchantment the way the
 *        reference Tool::useOn does.
 *
 * The level caps at 3 and the stack only takes the wear when a
 * one-in-(level+1) roll succeeds.
 *
 * @param held The stack whose enchantments are rolled.
 * @return True when the wear should be applied.
 */
bool CS_API rollUnbreaking(const ItemStack& held);

/**
 * @brief Adds wear to the player's held stack and breaks it at its
 *        limit.
 *
 * The damage accumulates on the stack's aux value. When it reaches the
 * held item definition's maxDurability() the stack breaks: the slot
 * empties and the vanilla break sound plays at the player. A no-op for
 * an empty hand or an item that is not damageable.
 *
 * @param player The wearing player.
 * @param damage Damage points to add.
 */
void CS_API applyHeldDamage(Player* player, int damage);

/**
 * @brief Breaks the player's held stack right away.
 *
 * The held slot empties and the vanilla break sound plays at the
 * player. A no-op without an inventory.
 *
 * @param player The holding player.
 */
void CS_API breakHeldItem(Player* player);

/**
 * @brief Plays the vanilla item break sound at the player's position.
 *
 * @param player The player whose position carries the sound.
 */
void CS_API playBreakSound(Player* player);

/**
 * @brief Returns the held item family's maximum durability.
 *
 * @param player The holding player.
 * @return Durability points before the held item breaks; 0 without a
 *         player, inventory or damageable held item.
 */
int CS_API heldMaxDurability(Player* player);

/**
 * @brief Returns the held stack's remaining durability.
 *
 * @param player The holding player.
 * @return Max durability minus the accumulated damage, clamped at 0;
 *         -1 without a damageable held item.
 */
int CS_API heldDurability(Player* player);

/**
 * @brief Sets the held stack's remaining durability.
 *
 * A value above the maximum clamps to it, 0 (or less) breaks the stack
 * through the vanilla break path. The held item must be damageable.
 *
 * @param player The holding player.
 * @param durability Remaining durability points to set.
 * @return True when the held stack was updated or broken, false when
 *         the player holds nothing damageable.
 */
bool CS_API setHeldDurability(Player* player, int durability);

} // namespace item
} // namespace cursestone
