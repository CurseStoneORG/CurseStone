/*
 _____                     _____ _
/  __ \                   /  ___| |
| |   | | | '__/ __|/ _ \`--. \ __/ _ \| '_ \ / _ \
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
// SPDX-License-Identifier: LGPL-3.0-or-later
// Human.cpp — the F10 equipment convenience surface. Everything routes
// through the player inventory when the human carries one; bare plugin
// humans (NPCs without setInventory) answer the empty stack and swallow
// writes instead of crashing.
#include "Human.h"
#include "inventory/PlayerInventory.h"
#include "item/ItemStack.h"

namespace cursestone::entity {

item::ItemStack Human::heldItem() const {
    auto* inv = const_cast<inventory::PlayerInventory*>(inv_.get());
    if (!inv)
        return item::ItemStack::EMPTY();
    return inv->getHeldItem();
}

void Human::setHeldItem(const item::ItemStack& stack) {
    if (!inv_)
        return;
    inv_->setItemInHand(stack);
}

item::ItemStack Human::armorAt(int slot) const {
    auto* inv = const_cast<inventory::PlayerInventory*>(inv_.get());
    if (!inv || slot < 0 || slot > 3)
        return item::ItemStack::EMPTY();
    return inv->getItem(inventory::PlayerInventory::ARMOR_OFFSET + slot);
}

void Human::setArmorAt(int slot, const item::ItemStack& stack) {
    if (!inv_ || slot < 0 || slot > 3)
        return;
    inv_->setItem(inventory::PlayerInventory::ARMOR_OFFSET + slot, stack);
}

} // namespace cursestone::entity
