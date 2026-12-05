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
// PlayerInventory.h — ported from the reference server API
//
// Player inventory: 36 main slots + 4 armor slots + 9 hotbar reference
// slots. The hotbar links hotbar indices (0..8) to inventory slots.
//
// Layout (mirrors the era reference):
//   slots 0..35  : main inventory (the bottom 36 of the 45-slot grid)
//   slots 36..39 : armor (helmet, chestplate, leggings, boots)
//   hotbar 0..8  : indices into the main inventory (default: 0..8)
//
// The "held slot" is the currently selected hotbar index (0..8).
#pragma once
#include "cursestone/CsExport.h"
#include "BaseInventory.h"
#include <array>
namespace cursestone::inventory {

// Backward-compat constants used by Player.cpp.
// SIZE is the number of slots EXCLUDING the 4 armor slots (the reference server's
// getSize() returns super.getSize() - 4). Total storage = SIZE + 4.
static constexpr int PLAYER_INV_MAIN_SIZE = 36;
static constexpr int PLAYER_INV_ARMOR_COUNT = 4;
static constexpr int PLAYER_INV_TOTAL = PLAYER_INV_MAIN_SIZE + PLAYER_INV_ARMOR_COUNT; // 40
static constexpr int PLAYER_INV_HOTBAR_SIZE = 9;

class CS_API PlayerInventory : public BaseInventory {
  public:
    // Backward-compat constants.
    static constexpr int SIZE = PLAYER_INV_MAIN_SIZE;         // 36
    static constexpr int ARMOR_OFFSET = PLAYER_INV_MAIN_SIZE; // 36
    static constexpr int HELMET = ARMOR_OFFSET;               // 36
    static constexpr int CHESTPLATE = ARMOR_OFFSET + 1;       // 37
    static constexpr int LEGGINGS = ARMOR_OFFSET + 2;         // 38
    static constexpr int BOOTS = ARMOR_OFFSET + 3;            // 39

    // Default constructor — used by Player.cpp. Creates a Player-type
    // inventory with 40 slots (36 main + 4 armor) and 9 hotbar indices.
    PlayerInventory();

    // ---- Hotbar / held slot ----
    int getHotbarSize() const {
        return PLAYER_INV_HOTBAR_SIZE;
    }
    int getHotbarSlotIndex(int index) const;
    void setHotbarSlotIndex(int index, int slot);

    int getHeldItemIndex() const {
        return itemInHandIndex_;
    }
    void setHeldItemIndex(int index);

    // Reference (the reference 0.15 implementation) setHeldItemIndex(index, sendToHolder,
    // slotMapping): MobEquipmentPacket is the ONLY client-driven place a
    // hotbar-position -> inventory-slot link may change. slotMapping is the
    // position's new inventory slot (the wire's padded absolute byte minus
    // the hotbar size), or -1 for a blank selection. Without this remap a
    // creative take that the client links to a non-default hotbar position
    // desyncs the held item: the server keeps the identity link, so the
    // holder reads an empty stack (bow unshootable) and viewers see no item.
    void setHeldItemIndex(int index, int slotMapping) {
        if (index < 0 || index >= PLAYER_INV_HOTBAR_SIZE)
            return;
        itemInHandIndex_ = index;
        if (slotMapping < 0 || slotMapping >= SIZE) {
            // Client selected a blank slot (wire byte 255): the position
            // links its OWN slot — the same fallback every inventory
            // resync sends on the wire (the 0.15.10 client copies link
            // values verbatim into FillingContainer::linked[] and
            // getItem(-1) yields an empty hand there). Slot index renders
            // empty exactly like a blank link (slot index is empty
            // whenever the client unlinked the position), and keeping a
            // REAL link on the server means a refill of that slot — a
            // ground pickup landing back in it — becomes the position's
            // held item again instead of reading getItem(-1) as an empty
            // hand (the bow stopped firing after a pickup until the
            // holder re-selected a slot).
            hotbar_[index] = index;
            return;
        }
        // If another position already links the mapped slot, swap the two
        // links: the client already performed the same swap client-side, so
        // no inventory packets need to be sent.
        for (int i = 0; i < PLAYER_INV_HOTBAR_SIZE; ++i) {
            if (i != index && hotbar_[i] == slotMapping) {
                hotbar_[i] = hotbar_[index];
                break;
            }
        }
        hotbar_[index] = slotMapping;
    }

    int heldSlot() const {
        return getHotbarSlotIndex(itemInHandIndex_);
    }
    void setHeldSlot(int slot);

    item::ItemStack getHeldItem() {
        return getItem(heldSlot());
    }
    bool setItemInHand(const item::ItemStack& item) {
        return setItem(heldSlot(), item);
    }

    // ---- Armor accessors (mirrors the era reference) ----
    item::ItemStack getHelmet() {
        return getItem(SIZE);
    }
    item::ItemStack getChestplate() {
        return getItem(SIZE + 1);
    }
    item::ItemStack getLeggings() {
        return getItem(SIZE + 2);
    }
    item::ItemStack getBoots() {
        return getItem(SIZE + 3);
    }

    bool setHelmet(const item::ItemStack& it) {
        return setItem(SIZE, it);
    }
    bool setChestplate(const item::ItemStack& it) {
        return setItem(SIZE + 1, it);
    }
    bool setLeggings(const item::ItemStack& it) {
        return setItem(SIZE + 2, it);
    }
    bool setBoots(const item::ItemStack& it) {
        return setItem(SIZE + 3, it);
    }

    item::ItemStack getArmorItem(int index) {
        return getItem(SIZE + index);
    }
    bool setArmorItem(int index, const item::ItemStack& it) {
        return setItem(SIZE + index, it);
    }

    std::array<item::ItemStack, 4> getArmorContents();
    void setArmorContents(const std::array<item::ItemStack, 4>& items);

    /**
     * @brief Wears one armor slot by the given cost after the Unbreaking
     *        roll, and breaks the armor when its damage reaches the
     *        material durability.
     *
     * @param index Armor slot index (0 = helmet .. 3 = boots).
     * @param cost Durability damage the slot takes on a successful roll.
     */
    void damageArmor(int index, int cost);

    // ---- the era reference overrides ----
    // getSize() returns the MAIN inventory size (36), NOT including armor.
    // The underlying storage has 40 slots (36 + 4 armor).
    int getSize() const override {
        return SIZE;
    }

    bool setItem(int index, const item::ItemStack& item) override;
    bool clear(int index) override;
    void clearAll() override;

    // sendSlot override: if the holder is the player themselves, use
    // windowid=0; otherwise use the player's windowId for this inventory.
    void sendSlot(int index, Player* player) override;
    void sendContents(Player* player) override;

    // Slot-change callback: called after setItem. Sends a confirmation
    // ContainerSetSlotPacket back to the holder so the client doesn't
    // revert the change (THIS WAS THE CREATIVE INVENTORY BUG FIX).
    void onSlotChange(int index, const item::ItemStack& before) override;

    // The player who owns this inventory. Set by Player on construction.
    // Used to know where to send slot-change packets.
    void setOwner(Player* p) {
        owner_ = p;
    }
    Player* getOwner() const {
        return owner_;
    }

  private:
    int itemInHandIndex_ = 0;
    std::array<int, PLAYER_INV_HOTBAR_SIZE> hotbar_;
    Player* owner_ = nullptr; // the Player who owns this inventory
};

} // namespace cursestone::inventory
