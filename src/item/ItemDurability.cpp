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
#include "ItemDurability.h"

#include "Item.h"
#include "Player.h"
#include "inventory/PlayerInventory.h"
#include "network/protocol/LevelSoundEventPacket.h"
#include "world/World.h"

#include <cstdlib>

namespace cursestone::item {

namespace {
// The wire damage field carries 15 bits ((damage << 8) | count); wear
// accumulation clamps here so it can never wrap into a fresh stack.
constexpr int kWireDamageMax = 0x7FFF;
} // namespace

bool rollUnbreaking(const ItemStack& held) {
    int level = held.enchantmentLevel(enchantment::ENCH_UNBREAKING);
    if (level > 3)
        level = 3;
    return std::rand() % (level + 1) == 0;
}

void playBreakSound(Player* player) {
    if (!player)
        return;
    world::World* lvl = player->getWorld();
    if (!lvl)
        return;
    // The vanilla break cue rides the 1.1.x sound channel's Break event
    // with no block payload, which makes the client play the generic
    // item break sound instead of a block dig sound.
    const math::Vector3& pos = player->position();
    lvl->broadcastLevelSoundEvent(
        (float)pos.x, (float)pos.y, (float)pos.z,
        network::protocol::LevelSoundEventPacket::SOUND_BREAK, 1, -1);
}

void breakHeldItem(Player* player) {
    auto* inv = player ? player->getInventory().get() : nullptr;
    if (!inv)
        return;
    inv->clear(inv->heldSlot());
    playBreakSound(player);
}

void applyHeldDamage(Player* player, int damage) {
    auto* inv = player ? player->getInventory().get() : nullptr;
    if (!inv || damage <= 0)
        return;
    ItemStack held = inv->getHeldItem();
    if (held.isEmpty())
        return;
    Item* def = Item::get(held.id);
    const int max = def ? def->maxDurability() : 0;
    if (max <= 0)
        return;
    int next = (int)held.meta + damage;
    if (next > kWireDamageMax)
        next = kWireDamageMax;
    if (next >= max) {
        breakHeldItem(player); // A depleted stack breaks.
        return;
    }
    held.meta = (uint16_t)next;
    inv->setItemInHand(held);
}

int heldMaxDurability(Player* player) {
    auto* inv = player ? player->getInventory().get() : nullptr;
    if (!inv)
        return 0;
    ItemStack held = inv->getHeldItem();
    if (held.isEmpty())
        return 0;
    Item* def = Item::get(held.id);
    return def ? def->maxDurability() : 0;
}

int heldDurability(Player* player) {
    const int max = heldMaxDurability(player);
    if (max <= 0)
        return -1;
    ItemStack held = player->getInventory()->getHeldItem();
    const int remaining = max - (int)held.meta;
    return remaining > 0 ? remaining : 0;
}

bool setHeldDurability(Player* player, int durability) {
    auto* inv = player ? player->getInventory().get() : nullptr;
    if (!inv)
        return false;
    ItemStack held = inv->getHeldItem();
    if (held.isEmpty())
        return false;
    Item* def = Item::get(held.id);
    const int max = def ? def->maxDurability() : 0;
    if (max <= 0)
        return false;
    if (durability < 0)
        durability = 0;
    if (durability > max)
        durability = max;
    if (durability == 0) {
        breakHeldItem(player);
        return true;
    }
    held.meta = (uint16_t)(max - durability);
    inv->setItemInHand(held);
    return true;
}

} // namespace cursestone::item
