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
// SPDX-License-Identifier: LGPL-3.0-or-later
// PlayerInventory.cpp — ported from the reference server API
#include "PlayerInventory.h"
#include "../Player.h"
#include "../item/ItemArmor.h"
#include "../item/ItemDurability.h"
#include "../item/enchantment/Enchantment.h"
#include "../network/protocol/ContainerSetContentPacket.h"
#include "../network/protocol/ContainerSetSlotPacket.h"
#include "../network/protocol/MobEquipmentPacket.h"
#include "../network/protocol/MobArmorEquipmentPacket.h"
#include "../utils/MainLogger.hpp"
#include <algorithm>
#include <cstring>

namespace cursestone::inventory {

// ---- Constructor ----
PlayerInventory::PlayerInventory()
    : BaseInventory(nullptr, InventoryType::get(InventoryType::PLAYER)) {
    // InventoryType PLAYER has defaultSize=49 (36+4+9). We use 40
    // (36 main + 4 armor) because hotbar is just a reference array,
    // not actual slots.
    size_ = PLAYER_INV_TOTAL; // 40
    hotbar_.fill(-1);
    // Default hotbar links: hotbar[0]→slot 0, hotbar[1]→slot 1, etc.
    for (int i = 0; i < PLAYER_INV_HOTBAR_SIZE; ++i) {
        hotbar_[i] = i;
    }
}

// ---- Hotbar ----
int PlayerInventory::getHotbarSlotIndex(int index) const {
    if (index >= 0 && index < PLAYER_INV_HOTBAR_SIZE)
        return hotbar_[index];
    return -1;
}

void PlayerInventory::setHotbarSlotIndex(int index, int slot) {
    if (index >= 0 && index < PLAYER_INV_HOTBAR_SIZE && slot >= -1 && slot < SIZE) {
        hotbar_[index] = slot;
    }
}

// ---- Held item index ----
void PlayerInventory::setHeldItemIndex(int index) {
    if (index >= 0 && index < PLAYER_INV_HOTBAR_SIZE) {
        itemInHandIndex_ = index;
        // the era reference: sendHeldItem(viewers) — we skip the broadcast here
        // and let Player::onUpdate handle MobEquipmentPacket.
    }
}

void PlayerInventory::setHeldSlot(int slot) {
    // A link below 0 would reintroduce the blank (-1) position state the
    // wire rule in setHeldItemIndex(index, slotMapping) exists to prevent:
    // heldSlot() would read getItem(-1) (empty hand) and held-item writes
    // would silently fail until the holder re-selected a slot.
    if (slot >= 0 && slot < SIZE) {
        setHotbarSlotIndex(itemInHandIndex_, slot);
    }
}

// ---- setItem / clear / clearAll ----
bool PlayerInventory::setItem(int index, const item::ItemStack& item) {
    if (index < 0 || index >= size_)
        return false;
    if (item.id == 0 || item.count <= 0)
        return clear(index);

    item::ItemStack old = getItem(index);
    slots_[index] = item;
    onSlotChange(index, old);
    return true;
}

bool PlayerInventory::clear(int index) {
    if (slots_.count(index)) {
        item::ItemStack old = slots_[index];
        slots_.erase(index);
        onSlotChange(index, old);
    }
    return true;
}

void PlayerInventory::clearAll() {
    int limit = SIZE + 4;
    for (int i = 0; i < limit; ++i)
        clear(i);
}

// ---- Armor ----
std::array<item::ItemStack, 4> PlayerInventory::getArmorContents() {
    std::array<item::ItemStack, 4> armor;
    for (int i = 0; i < 4; ++i) {
        armor[i] = getItem(SIZE + i);
    }
    return armor;
}

void PlayerInventory::setArmorContents(const std::array<item::ItemStack, 4>& items) {
    for (int i = 0; i < 4; ++i) {
        if (items[i].id == 0) {
            clear(SIZE + i);
        } else {
            setItem(SIZE + i, items[i]);
        }
    }
}

// Reference PlayerInventory::damageArmor: the Unbreaking roll decides
// whether the hit lands on the armor at all, and a depleted armor breaks.
void PlayerInventory::damageArmor(int index, int cost) {
    if (index < 0 || index >= PLAYER_INV_ARMOR_COUNT || cost <= 0)
        return;
    const int slot = SIZE + index;
    item::ItemStack armor = getItem(slot);
    if (armor.isEmpty())
        return;
    item::Item* def = item::Item::get(armor.id);
    auto* armorDef = def ? dynamic_cast<item::ItemArmor*>(def) : nullptr;
    if (!armorDef)
        return;
    // Reference Armor::useOn Unbreaking survival table (level 0..3):
    // 100/80/73/70 percent chance the armor takes the wear.
    int unbreaking = armor.enchantmentLevel(item::enchantment::ENCH_UNBREAKING);
    if (unbreaking > 3)
        unbreaking = 3;
    static constexpr int kUnbreakingSurvival[4] = {100, 80, 73, 70};
    if (std::rand() % 100 >= kUnbreakingSurvival[unbreaking])
        return;
    armor.meta = (uint16_t)(armor.meta + cost);
    if (armor.meta >= armorDef->maxDurability()) {
        clear(slot);
        // The vanilla break cue: an exhausted piece plays the item break
        // sound at its wearer before the armor window update lands.
        item::playBreakSound(owner_);
        return;
    }
    setItem(slot, armor);
}

// ---- onSlotChange (THE KEY FIX FOR CREATIVE INVENTORY) ----
void PlayerInventory::onSlotChange(int index, const item::ItemStack& before) {
    // CRITICAL: send a ContainerSetSlotPacket back to the owner so the
    // client confirms the slot change. Without this, MCPE 0.15.x reverts
    // the slot visually — the item disappears from the client UI even
    // though it's in the server's inventory. This was the root cause of
    // the "can't take items from creative" bug.
    if (owner_) {
        sendSlot(index, owner_);
        // A change to the held slot must reach other clients too: remote
        // players render the owner's hand item only from MobEquipmentPacket
        // (reference PlayerInventory::sendHeldItem(holder viewers)). This
        // covers every server-side change — consumed food/potions, milk
        // buckets, bow durability, creative grants, commands.
        if (index == heldSlot())
            owner_->broadcastHeldItemToViewers();
    }
}

// ---- sendContents ----
// BUG FIX: same missing "9 dummy AIR slots" padding as
// Player::sendInventory() in Player.cpp — see the comment there for the
// full explanation (real reference server's PlayerInventory::sendContents() pads 9
// extra AIR slots because the MCPE 0.15.x client under-renders windowid=0
// by exactly 9 slots otherwise). This override isn't currently called
// anywhere (Player::sendInventory() builds windowid=0 by hand instead),
// but it's part of the public Inventory interface, so keep it consistent
// with the real fix in case something starts calling it.
void PlayerInventory::sendContents(Player* player) {
    if (!player)
        return;
    auto pk = std::make_shared<network::protocol::ContainerSetContentPacket>();
    pk->windowid = 0; // SPECIAL_INVENTORY
    pk->slots.reserve(SIZE + 9);
    for (int i = 0; i < SIZE; ++i) {
        pk->slots.push_back(getItem(i));
    }
    for (int i = 0; i < 9; ++i) {
        pk->slots.push_back(item::ItemStack::EMPTY());
    }
    // Hotbar link indices. Same rule as Player::sendInventory(): a blank
    // position links its own slot (i) instead of -1 — the 0.15.10 client
    // copies link values verbatim into FillingContainer::linked[] and
    // getItem(-1) yields an empty hand there, which desynced the held item
    // (the bow stopped firing after a pickup until re-selecting a slot).
    for (int i = 0; i < PLAYER_INV_HOTBAR_SIZE; ++i) {
        int idx = getHotbarSlotIndex(i);
        // Blank link falls back to the position's own slot (padded like
        // every other link): slot i -> wire i + 9.
        pk->hotbar.push_back(idx <= -1 ? i + 9 : idx + 9);
    }
    player->sendPacket(pk);
}

// ---- sendSlot ----
void PlayerInventory::sendSlot(int index, Player* player) {
    if (!player)
        return;
    auto pk = std::make_shared<network::protocol::ContainerSetSlotPacket>();
    pk->slot = static_cast<int16_t>(index);
    pk->hotbarSlot = static_cast<int16_t>(index);
    auto item = getItem(index);
    pk->itemId = static_cast<int16_t>(item.id);
    pk->itemCount = item.count;
    pk->itemDamage = static_cast<int16_t>(item.meta);
    // The confirmation slot MUST carry the stack's NBT blob. This packet
    // is what the client uses to re-render the slot after every change;
    // without the {display:{Name}} compound a custom-named stack was
    // re-drawn with its default name (the "sword without its custom
    // name" bug — the inventory data was correct, only this ack was
    // lossy). the era reference's ContainerSetSlotPacket encodes the full
    // putSlot() payload exactly like this.
    pk->itemNbt = item.nbt;

    // Determine windowid.
    if (player == owner_) {
        // The owner gets windowid=0 (main inventory) or 0x78 (armor).
        if (index >= SIZE && index < SIZE + 4) {
            pk->windowid = network::protocol::ContainerSetSlotPacket::SPECIAL_ARMOR;
            pk->slot = static_cast<int16_t>(index - SIZE);
        } else {
            pk->windowid = network::protocol::ContainerSetSlotPacket::SPECIAL_INVENTORY;
        }
    } else {
        pk->windowid = 0; // fallback
    }
    player->sendPacket(pk);
}

} // namespace cursestone::inventory
