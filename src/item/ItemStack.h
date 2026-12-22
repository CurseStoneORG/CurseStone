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
// ItemStack — lightweight value type used by Inventory / Tile
// containers. Holds (item_id, meta, count) plus the enchantment list and
// the raw NBT compound blob. Conversion to/from the polymorphic Item*
// happens at the inventory boundary.
#pragma once
#include "cursestone/CsExport.h"
#include <cstdint>
#include <string>
#include "item/enchantment/EnchantmentList.h"
namespace cursestone::item {
struct CS_API ItemStack {
    uint16_t id = 0;
    // The 1.1.x wire packs this as (damage << 8) | count: block data for
    // block items, the wear count for tools, bows, flint-and-steel and
    // armor. The wire damage field is 15 bits wide — diamond tools wear
    // out at 1562, past the range a byte can hold.
    uint16_t meta = 0;
    int count = 0;
    // Raw little-endian network NBT compound of this stack (the exact
    // bytes the 0.15.10 client expects after the slot's nbtLen short —
    // the era reference Item tags). Empty string = no NBT. A custom item name is
    // stored as the compound {display:{Name:"..."}}; build it with
    // item::buildDisplayNbt(). The blob travels verbatim in every packet
    // that carries a slot (ContainerSetSlot / ContainerSetContent /
    // MobEquipment / AddItemEntity), which is what makes named items
    // survive inventory moves, being dropped and being picked up.
    std::string nbt;
    // The stack's enchantments (the item NBT's "ench" tag). The era reference reads
    // them from the NBT; CurseStone does not load that tag yet, so the list
    // starts empty — but the damage system ALREADY consults it (armor EPF,
    // the weapon's Knockback / Fire Aspect / Sharpness), so as soon
    // as item NBT is read, the enchantments start counting
    // without touching the pipeline.
    enchantment::EnchantmentList ench;
    bool isEmpty() const {
        return count <= 0 || id == 0;
    }
    static ItemStack EMPTY() {
        return {0, 0, 0, {}, {}};
    }
    // Enchantment level on this stack (0 = not present).
    int enchantmentLevel(enchantment::EnchantmentId e) const {
        return (int)ench.level(e);
    }
    // Two stacks merge only when their NBT blobs are identical —
    // otherwise a named item would silently lose its name by merging
    // into an unnamed pile (the reference server Item::equals compares the compound tag).
    bool sameItem(const ItemStack& o) const {
        return id == o.id && meta == o.meta && nbt == o.nbt;
    }
};
} // namespace cursestone::item
