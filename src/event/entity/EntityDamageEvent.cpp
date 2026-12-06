/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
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
#include "EntityDamageEvent.h"

#include "Player.h"
#include "entity/Effect.h"
#include "entity/Living.h"
#include "inventory/PlayerInventory.h"
#include "item/Item.h"
#include "item/ItemArmor.h"
#include "item/enchantment/Enchantment.h"

#include <algorithm>
#include <cstdlib>

namespace cursestone::event::entity {

// Reference EntityDamageEvent construction: fills the victim-side rate
// modifiers before the event fires. Resistance covers every living victim
// on every cause except VOID; armor points, Protection EPF, Fire
// Protection and Thorns levels cover player victims wearing armor on the
// causes the model defends against.
void EntityDamageEvent::applyReferenceModifiers() {
    if (!entity)
        return; // Mob-record victims carry no effects and no inventory.
    auto* living = dynamic_cast<cursestone::entity::Living*>(entity);
    if (!living)
        return;

    // Resistance: 20% per level, clamped at zero; the VOID cause bypasses it.
    if (cause != DamageCause::VOID) {
        if (const cursestone::entity::Effect* res = living->getEffect(cursestone::entity::EFF_RESISTANCE)) {
            float level = 1.0f - 0.20f * (res->amplifier() + 1);
            if (level < 0.0f)
                level = 0.0f;
            setRateDamage(level, MODIFIER_RESISTANCE);
        }
    }

    auto* player = dynamic_cast<cursestone::Player*>(entity);
    if (!player || !player->getInventory())
        return; // Armor, protection and thorns are player-inventory driven.

    switch (cause) {
    case DamageCause::CONTACT:
    case DamageCause::ENTITY_ATTACK:
    case DamageCause::PROJECTILE:
    case DamageCause::ENTITY_EXPLOSION:
    case DamageCause::BLOCK_EXPLOSION:
    case DamageCause::FIRE:
    case DamageCause::LAVA: {
        int points = 0;
        bool used[DAMAGE_ARMOR_SLOTS] = {};
        for (int i = 0; i < DAMAGE_ARMOR_SLOTS; ++i) {
            cursestone::item::ItemStack armor = player->getInventory()->getArmorItem(i);
            cursestone::item::Item* def = cursestone::item::Item::get(armor.id);
            if (def && def->isArmor()) {
                points += static_cast<cursestone::item::ItemArmor*>(def)->defensePoints();
                used[i] = true;
            }
        }
        if (points != 0)
            setRateDamage(1.0f - 0.04f * points, MODIFIER_ARMOR);

        // Fire Protection doubles on fire-family causes and Projectile
        // Protection doubles on projectiles; plain Protection always counts.
        cursestone::item::enchantment::EnchantmentId special = cursestone::item::enchantment::ENCH_PROTECTION;
        bool has_special = false;
        if (cause == DamageCause::FIRE || cause == DamageCause::LAVA) {
            special = cursestone::item::enchantment::ENCH_FIRE_PROTECTION;
            has_special = true;
        } else if (cause == DamageCause::PROJECTILE) {
            special = cursestone::item::enchantment::ENCH_PROJECTILE_PROTECTION;
            has_special = true;
        }

        int epf = 0;
        for (int i = 0; i < DAMAGE_ARMOR_SLOTS; ++i) {
            if (!used[i])
                continue;
            cursestone::item::ItemStack armor = player->getInventory()->getArmorItem(i);
            epf += armor.enchantmentLevel(cursestone::item::enchantment::ENCH_PROTECTION);
            fire_protect_level_ =
                std::max(fire_protect_level_, armor.enchantmentLevel(cursestone::item::enchantment::ENCH_FIRE_PROTECTION));
            const int thorns = armor.enchantmentLevel(cursestone::item::enchantment::ENCH_THORNS);
            if (thorns > 0)
                thorns_levels_[i] = thorns;
            if (has_special)
                epf += 2 * armor.enchantmentLevel(special);
        }
        // The reference rolls the EPF between 50% and 100% and caps it at 20.
        if (epf != 0) {
            epf = std::min(20, (int)std::ceil((float)epf * ((std::rand() % 51 + 50) / 100.0f)));
            setRateDamage(1.0f - 0.04f * epf, MODIFIER_PROTECTION);
        }
        break;
    }
    case DamageCause::FALL: {
        // Feather Falling: only the boots defend a fall, plain Protection
        // plus a tripled Feather Falling level.
        cursestone::item::ItemStack boots = player->getInventory()->getBoots();
        cursestone::item::Item* def = cursestone::item::Item::get(boots.id);
        if (def && def->isArmor()) {
            int epf = boots.enchantmentLevel(cursestone::item::enchantment::ENCH_PROTECTION);
            epf += 3 * boots.enchantmentLevel(cursestone::item::enchantment::ENCH_FEATHER_FALLING);
            if (epf != 0) {
                epf = std::min(20, (int)std::ceil((float)epf * ((std::rand() % 51 + 50) / 100.0f)));
                setRateDamage(1.0f - 0.04f * epf, MODIFIER_PROTECTION);
            }
        }
        break;
    }
    default:
        break;
    }
}

// Reference createThornsDamage: one random thorns armor strikes back with
// a 15% chance per thorns level, dealing 1-4 damage.
void EntityDamageEvent::createThornsDamage() {
    int slots = 0;
    int slot_indexes[DAMAGE_ARMOR_SLOTS] = {};
    for (int i = 0; i < DAMAGE_ARMOR_SLOTS; ++i) {
        if (thorns_levels_[i] > 0)
            slot_indexes[slots++] = i;
    }
    if (slots == 0)
        return;
    const int picked = slot_indexes[std::rand() % slots];
    thorns_armor_ = picked;
    if (std::rand() % 100 < thorns_levels_[picked] * 15)
        thorns_damage_ = (float)(std::rand() % 4 + 1);
}

// Reference useArmors: survival player victims wear every armor slot this
// event charged. The Unbreaking roll and the depletion check live in
// PlayerInventory::damageArmor.
bool EntityDamageEvent::useArmors() {
    auto* player = entity ? dynamic_cast<cursestone::Player*>(entity) : nullptr;
    if (!player || !player->getInventory())
        return false;
    if (!player->isSurvival() || player->isDead())
        return false;
    for (int i = 0; i < DAMAGE_ARMOR_SLOTS; ++i) {
        if (used_armors_[i] <= 0)
            continue;
        cursestone::item::ItemStack armor = player->getInventory()->getArmorItem(i);
        cursestone::item::Item* def = cursestone::item::Item::get(armor.id);
        if (def && def->isArmor())
            player->getInventory()->damageArmor(i, used_armors_[i]);
    }
    return true;
}

} // namespace cursestone::event::entity
