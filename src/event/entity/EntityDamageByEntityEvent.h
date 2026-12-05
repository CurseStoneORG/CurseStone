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
// EntityDamageByEntityEvent.h — ported from the reference server API
#pragma once
#include "cursestone/CsExport.h"
#include "EntityDamageEvent.h"
namespace cursestone {
namespace entity {
class CS_API Entity;
}
}
namespace cursestone::event::entity {
class CS_API EntityDamageByEntityEvent : public EntityDamageEvent {
  public:
    cursestone::entity::Entity* damager = nullptr;

    // `cause` defaults to ENTITY_ATTACK (melee). World::tickArrows passes
    // DamageCause::PROJECTILE so Lua listeners can tell bow hits from
    // punches (the reference server keeps the cause from the source event too).
    // Mob victims pass entity = nullptr plus their runtime id and network
    // type so listeners can still identify the victim.
    EntityDamageByEntityEvent(cursestone::entity::Entity* e, float amount,
                              cursestone::entity::Entity* d,
                              DamageCause c = DamageCause::ENTITY_ATTACK,
                              int64_t mobEid = 0, int32_t mobType = 0)
        : EntityDamageEvent(e, amount, c, mobEid, mobType), damager(d) {
    }

    const std::string& eventName() const override {
        static std::string n = "EntityDamageByEntityEvent";
        return n;
    }

    /**
     * @brief Returns the knockback strength this hit applies to the victim.
     *
     * @return The knockback base (0.4 unless the attacker overrode it).
     */
    float getKnockBack() const {
        return knock_back_;
    }

    /**
     * @brief Overrides the knockback strength this hit applies to the victim.
     *
     * @param knockBack The new knockback base.
     */
    void setKnockBack(float knockBack) {
        knock_back_ = knockBack;
    }

    /**
     * @brief Fills the attacker-side rate modifiers of the reference damage
     *        model: Strength raises the final damage by 30% per level and
     *        Weakness lowers it by 20% per level (clamped at zero).
     */
    void addAttackerModifiers();

  private:
    float knock_back_ = 0.4f;
};
} // namespace
