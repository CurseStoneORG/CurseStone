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
#include "cursestone/CsExport.h"
#include "Living.h"
#include <memory>
#include <string>
namespace cursestone::inventory {
class CS_API PlayerInventory;
}
namespace cursestone::item {
struct CS_API ItemStack;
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

    // ---- The canonical default skin and the wire name (F10 NPCs) ----
    // The PlayerListPacket ADD entry hands the client the raw texture it
    // parses to render a human body; the 0.15.10 client dies on an empty
    // or odd-sized blob (the era reference's Human::spawnTo refused any
    // skin under 64*32*4 bytes for exactly that reason). Every wire face
    // that cannot prove a client-supplied skin carries these instead, so
    // a spawn with empty skin fields stays a visible, loadable NPC.
    static const std::string& defaultSkinData();
    static const std::string& defaultSkinId();
    // The name the player-list ADD entry and the AddPlayerPacket username
    // carry: the nametag with control characters (newlines included)
    // stripped and a byte ceiling. Formatting codes survive; the full
    // tag — codes and newlines alike — stays in the nametag metadata the
    // client renders above the head. Empty input yields "NPC".
    static std::string wireName(const std::string& tag);
    // True when a skin blob has the exact size a 0.15.10 client parses
    // (64x32 or 64x64 raw RGBA — the login-decoded shape a real client
    // sends). Everything else must be swapped for defaultSkinData() on
    // any wire face.
    static bool isWireSafeSkinSize(size_t bytes);

    // ---- Held item and armor (F10) ----
    // Convenience over the player inventory; a bare NPC materializes its
    // own inventory on the first setter call, so the setters always work.
    // Every successful change re-sends the wire equipment to the body's
    // current viewers through the world (World::refreshEntityEquipment),
    // so a spawned NPC picks up the stack live — no respawn needed.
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
