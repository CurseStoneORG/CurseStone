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

// Base class for inventory items. Subclasses are registered instances
// retrieved through Item::get(id).
#pragma once
#include "cursestone/CsExport.h"
#include "item/enchantment/EnchantmentList.h"
#include <cstdint>
#include <string>
#include <vector>
#include <memory>

namespace cursestone {
class CS_API Player; // Provides the hunger and eating effect hooks.
namespace entity {
class CS_API Entity;
}
}

namespace cursestone::item {
class CS_API Item {
  public:
    Item(uint16_t id, uint8_t meta = 0, int count = 1) : id_(id), meta_(meta), count_(count) {
    }
    virtual ~Item() = default;
    uint16_t id() const {
        return id_;
    }
    uint8_t meta() const {
        return meta_;
    }
    int count() const {
        return count_;
    }
    void setMeta(uint8_t m) {
        meta_ = m;
    }
    void setCount(int c) {
        count_ = c;
    }
    virtual std::string name() const {
        return std::string("Item#") + std::to_string(id_);
    }
    // Return the maximum stack size.
    virtual int maxStackSize() const {
        return 64;
    }
    /**
     * @brief Returns the attack damage this item deals as the melee base.
     *
     * The default of 1 is the fist damage every non-tool item shares;
     * tools override it with the per-type material table.
     *
     * @return The base attack damage.
     */
    virtual float getAttackDamage() const {
        return 1.0f;
    }
    /**
     * @brief Returns the melee damage this item deals to a specific victim
     *        including its weapon enchantments.
     *
     * Mirrors the reference Item::getModifyAttackDamage: Sharpness adds
     * 0.5 per level plus one, Smite adds 2.5 per level against undead
     * victims and Bane of Arthropods adds 2.5 per level against arthropod
     * victims. The enchantment levels come from the held stack, not from
     * the registered item flyweight.
     *
     * @param victimNetworkId Protocol-84 network id of the victim (0 for
     *                        players and unknown bodies).
     * @param ench Enchantment list of the held stack.
     * @return The modified attack damage.
     */
    virtual float getModifyAttackDamage(int32_t victimNetworkId,
                                        const enchantment::EnchantmentList& ench) const;
    /**
     * @brief Entity overload of getModifyAttackDamage.
     *
     * @param target The victim entity.
     * @param ench Enchantment list of the held stack.
     * @return The modified attack damage.
     */
    float getModifyAttackDamage(const cursestone::entity::Entity* target,
                                const enchantment::EnchantmentList& ench) const;
    // Check whether the item is a tool with durability.
    virtual bool isTool() const {
        return false;
    }
    /**
     * @brief Returns the durability points this item family can take
     *        before it breaks.
     *
     * Tools, bows, flint-and-steel, shears and armor override this with
     * their material tables. A 0 marks the item as not damageable: it
     * never takes wear and never breaks.
     *
     * @return Durability points before the item breaks; 0 when it never
     *         wears.
     */
    virtual int maxDurability() const {
        return 0;
    }
    // Check whether the item can be worn as armor.
    virtual bool isArmor() const {
        return false;
    }
    // Check whether the item can be eaten.
    virtual bool isFood() const {
        return false;
    }
    // Return whether a specific item variant is edible. Some items
    // carry their food behavior in the meta (a milk bucket is
    // BUCKET with aux 1 on the 0.15 wire — id 335 never appears), so
    // the consume path always asks with the held stack's meta.
    virtual bool isFood(uint8_t) const {
        return isFood();
    }
    virtual int foodPoints() const {
        return 0;
    }
    // Return food values for a specific item variant.
    virtual int foodPoints(uint8_t) const {
        return foodPoints();
    }
    virtual float foodSaturation(uint8_t) const {
        return 0.6f;
    }
    // Check whether the item can be eaten at full hunger.
    virtual bool alwaysEdible() const {
        return false;
    }
    // Return whether a specific item variant can always be eaten.
    virtual bool alwaysEdible(uint8_t) const {
        return alwaysEdible();
    }
    // Return the item left after eating, or 0 if there is none.
    virtual uint16_t eatResidueId() const {
        return 0;
    }
    // Variant-aware residue (milk leaves an empty bucket, potions a
    // glass bottle); the consume path passes the held stack's meta.
    virtual uint16_t eatResidueId(uint8_t) const {
        return eatResidueId();
    }
    // Apply eating effects for the specified item variant.
    virtual void applyEatEffects(Player&, uint8_t) const {}
    // Retrieve the registered item, using its block definition when applicable.
    static Item* get(uint16_t id);
    static void registerItem(std::unique_ptr<Item> b);
    // Register all built-in items.
    static void registerAll();

  private:
    uint16_t id_;
    uint8_t meta_;
    int count_;
    // Non-owning flyweight table (bodies deliberately outlive their
    // unique_ptr and are never deleted — see Item.cpp registry()).
    static std::vector<Item*>& registry();
};
} // namespace cursestone::item