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
#pragma once
#include "cursestone/CsExport.h"

#include "event/Event.h"
#include <array>
#include <string>
#include "event/Cancellable.h"

namespace cursestone::entity {
class CS_API Entity;
}

namespace cursestone::event::entity {

// Fired before damage is applied; listeners can modify the amount or cancel it.
enum class DamageCause {
    CUSTOM = 0,
    ENTITY_ATTACK = 1,
    CONTACT = 2,     // Contact damage, such as touching fire.
    FALL = 3,        // Fall damage.
    LAVA = 4,        // Lava contact.
    FIRE = 5,        // Contact with fire.
    FIRE_TICK = 6,   // Ongoing fire damage.
    DROWNING = 7,    // Suffocation underwater.
    CACTUS = 8,      // Cactus contact.
    STARVATION = 9,  // Damage caused by an empty hunger bar.
    VOID = 10,       // Falling into the void.
    PROJECTILE = 11, // Projectile damage; used as a fallback if the shooter is offline.
    MAGIC = 12,      // Potion damage, such as poison, wither, or harming.
    ENTITY_EXPLOSION = 13, // Damage from an entity-sourced blast (TNT, creeper).
    BLOCK_EXPLOSION = 14,  // Damage from a block-sourced blast (bed in the Nether).
};

// Modifier indexes of the reference damage model. Additive modifiers
// (read with getDamage) store absolute damage values; rate modifiers
// (read with getRateDamage) store multiplicative factors applied in
// getFinalDamage(). MODIFIER_BASE is the source damage the attack was
// built from and is mirrored by the public `amount` field.
enum DamageModifier : int {
    MODIFIER_BASE = 0,
    MODIFIER_RESISTANCE = 1,
    MODIFIER_ARMOR = 2,
    MODIFIER_PROTECTION = 3,
    MODIFIER_STRENGTH = 4,
    MODIFIER_WEAKNESS = 5,
    MODIFIER_COUNT = 6,
};

// Armor slots tracked by the armor-wear and thorns bookkeeping.
constexpr int DAMAGE_ARMOR_SLOTS = 4;

class CS_API EntityDamageEvent : public Event, public Cancellable {
  public:
    cursestone::entity::Entity* entity;
    float amount = 0.0f;
    DamageCause cause = DamageCause::CUSTOM;
    // Mob victims are world records without a C++ Entity object: when
    // `entity` is null and victimEid is non-zero, the victim is the world
    // mob record with that runtime id (victimType = protocol-84 network
    // id). Player victims leave both at zero and carry the Entity pointer.
    int64_t victimEid = 0;
    int32_t victimType = 0;

    EntityDamageEvent(cursestone::entity::Entity* e = nullptr, float amt = 0.0f,
                      DamageCause c = DamageCause::CUSTOM, int64_t mobEid = 0,
                      int32_t mobType = 0)
        : entity(e), amount(amt), cause(c), victimEid(mobEid), victimType(mobType) {
        original_damage_[MODIFIER_BASE] = amt;
    }

    const std::string& eventName() const override {
        static std::string n = "EntityDamageEvent";
        return n;
    }

    // ---- Reference damage-model modifiers ----

    /**
     * @brief Returns the additive value of a damage modifier.
     *
     * @param modifier One of the DamageModifier indexes.
     * @return The stored modifier value, or 0 when the modifier is unset.
     */
    float getDamage(int modifier = MODIFIER_BASE) const {
        if (modifier < 0 || modifier >= MODIFIER_COUNT)
            return 0.0f;
        return modifier == MODIFIER_BASE ? amount : modifier_damage_[modifier];
    }

    /**
     * @brief Overwrites the additive value of a damage modifier.
     *
     * @param damage The new modifier value.
     * @param modifier One of the DamageModifier indexes.
     */
    void setDamage(float damage, int modifier = MODIFIER_BASE) {
        if (modifier < 0 || modifier >= MODIFIER_COUNT)
            return;
        if (modifier == MODIFIER_BASE)
            amount = damage;
        else
            modifier_damage_[modifier] = damage;
    }

    /**
     * @brief Returns the modifier value the event was constructed with.
     *
     * Only MODIFIER_BASE carries an original value; other indexes return 0.
     *
     * @param modifier One of the DamageModifier indexes.
     * @return The original modifier value.
     */
    float getOriginalDamage(int modifier = MODIFIER_BASE) const {
        if (modifier < 0 || modifier >= MODIFIER_COUNT)
            return 0.0f;
        return original_damage_[modifier];
    }

    /**
     * @brief Returns the multiplicative factor of a rate modifier.
     *
     * @param modifier One of the DamageModifier indexes.
     * @return The stored rate, or 1 when the modifier is unset.
     */
    float getRateDamage(int modifier = MODIFIER_BASE) const {
        if (modifier < 0 || modifier >= MODIFIER_COUNT || modifier == MODIFIER_BASE)
            return 1.0f;
        return modifier_rates_[modifier];
    }

    /**
     * @brief Sets the multiplicative factor of a rate modifier.
     *
     * @param rate The new multiplicative factor.
     * @param modifier One of the DamageModifier indexes; MODIFIER_BASE is
     *                 not a rate and is ignored.
     */
    void setRateDamage(float rate, int modifier) {
        if (modifier <= MODIFIER_BASE || modifier >= MODIFIER_COUNT)
            return;
        modifier_rates_[modifier] = rate;
    }

    /**
     * @brief Returns whether a modifier holds a value on this event.
     *
     * @param modifier One of the DamageModifier indexes.
     * @return True when the modifier was written by the pipeline or a listener.
     */
    bool isApplicable(int modifier) const {
        if (modifier < 0 || modifier >= MODIFIER_COUNT)
            return false;
        return modifier == MODIFIER_BASE || modifier_damage_[modifier] != 0.0f;
    }

    /**
     * @brief Computes the damage that reaches the victim.
     *
     * The base value is multiplied by every set rate modifier, then every
     * set additive modifier except the base is added on top.
     *
     * @return The finalized damage.
     */
    float getFinalDamage() const {
        float damage = amount;
        for (int i = MODIFIER_BASE + 1; i < MODIFIER_COUNT; ++i)
            damage *= modifier_rates_[i];
        for (int i = MODIFIER_BASE + 1; i < MODIFIER_COUNT; ++i) {
            if (modifier_damage_[i] != 0.0f)
                damage += modifier_damage_[i];
        }
        return damage;
    }

    /**
     * @brief Returns the highest Fire Protection level found on the armors
     *        the victim used, or 0 when none carried it.
     *
     * @return The Fire Protection level.
     */
    int getFireProtectLevel() const {
        return fire_protect_level_;
    }

    /**
     * @brief Returns the armor slots this event will wear and their wear
     *        cost per slot.
     *
     * @return Per-slot cost array; a zero slot is not worn by this event.
     */
    const std::array<int, DAMAGE_ARMOR_SLOTS>& getUsedArmors() const {
        return used_armors_;
    }

    /**
     * @brief Rolls the thorns retaliation of the victim's armor.
     *
     * Picks one of the armors that carried Thorns and, with a 15% chance
     * per thorns level, deals 1-4 damage to the attacker. Call once after
     * the event fired and read the result with getThornsDamage().
     */
    void createThornsDamage();

    /**
     * @brief Returns the thorns damage rolled by createThornsDamage().
     *
     * @return The rolled thorns damage, or 0 when thorns did not trigger.
     */
    float getThornsDamage() const {
        return thorns_damage_;
    }

    /**
     * @brief Marks the armor that produced the thorns damage as worn,
     *        tripling its wear cost in useArmors().
     *
     * @return True when a thorns armor was marked.
     */
    bool setThornsArmorUse() {
        if (thorns_armor_ < 0)
            return false;
        used_armors_[thorns_armor_] = 3;
        return true;
    }

    /**
     * @brief Wears the armors the victim used against this event.
     *
     * Only survival player victims carry armors; each used slot loses its
     * wear cost (1 per hit, 3 for the thorns armor) after the Unbreaking
     * roll, and a depleted armor breaks. Does nothing for other victims.
     *
     * @return True when the victim was a player whose armors were worn.
     */
    bool useArmors();

    /**
     * @brief Fills the victim-side modifiers of the reference damage
     *        model: Resistance for every living victim, and armor points,
     *        Protection EPF, Fire Protection and Thorns levels for player
     *        victims wearing armor on the causes the model covers.
     */
    void applyReferenceModifiers();

  private:
    // Additive values per modifier index; MODIFIER_BASE lives in `amount`.
    float modifier_damage_[MODIFIER_COUNT] = {};
    // Multiplicative factors per modifier index; unset rates stay 1.
    float modifier_rates_[MODIFIER_COUNT] = {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f};
    // Construction-time snapshot of the additive values.
    std::array<float, MODIFIER_COUNT> original_damage_ = {};
    // Per-armor-slot wear cost this event charges (0 = not used).
    std::array<int, DAMAGE_ARMOR_SLOTS> used_armors_ = {};
    // Thorns level per armor slot (0 = no thorns on that slot).
    std::array<int, DAMAGE_ARMOR_SLOTS> thorns_levels_ = {};
    // Armor slot the thorns roll picked; -1 when no thorns armor exists.
    int thorns_armor_ = -1;
    float thorns_damage_ = 0.0f;
    int fire_protect_level_ = 0;
};

} // namespace cursestone::event::entity