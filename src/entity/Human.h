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
// Human — base class for human entities (Players and NPC villagers).
// Holds inventory, armor, food, experience, and the skin the client
// renders. Player subclass adds network session handling.
#pragma once
#include "Living.h"
#include <memory>
#include <string>
namespace cursestone::inventory {
class PlayerInventory;
}
namespace cursestone::item {
struct ItemStack;
}
namespace cursestone::entity {
class CS_API Human : public Living {
  public:
    using Living::Living;
    void setInventory(std::shared_ptr<inventory::PlayerInventory> inv) {
        inv_ = std::move(inv);
    }
    std::shared_ptr<inventory::PlayerInventory> inventory() const {
        return inv_;
    }

    // ---- Skin (F10) ----
    // The skin the client renders for this human. Players override the
    // getters with the login packet's blob (Player::skinId/skinData);
    // plugin humans (NPCs) carry their own pair, which the world hands
    // to the spawn face through the player-list packet.
    virtual const std::string& skinId() const {
        return skin_id_;
    }
    virtual const std::string& skinData() const {
        return skin_data_;
    }
    virtual void setSkin(const std::string& id, const std::string& data) {
        skin_id_ = id;
        skin_data_ = data;
    }

    // ---- Held item and armor (F10) ----
    // Convenience over the player inventory. When this human has no
    // inventory (a bare NPC before setInventory) the getters answer
    // the empty stack and the setters are no-ops.
    item::ItemStack heldItem() const;
    void setHeldItem(const item::ItemStack& stack);
    // Armor slots: 0 = helmet, 1 = chestplate, 2 = leggings, 3 = boots.
    item::ItemStack armorAt(int slot) const;
    void setArmorAt(int slot, const item::ItemStack& stack);

    int foodLevel() const {
        return food_;
    }
    void setFoodLevel(int f) {
        food_ = f;
    }
    float saturation() const {
        return saturation_;
    }
    void setSaturation(float s) {
        saturation_ = s;
    }
    int experience() const {
        return xp_;
    }
    void setExperience(int x) {
        xp_ = x;
    }

  protected:
    std::shared_ptr<inventory::PlayerInventory> inv_;
    std::string skin_id_;   // NPC skin pair (players override the getters).
    std::string skin_data_;
    int food_ = 20;
    float saturation_ = 5.0f;
    int xp_ = 0;
};
} // namespace
