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
#include "EntityDamageByEntityEvent.h"

#include "entity/Effect.h"
#include "entity/Living.h"

namespace cursestone::event::entity {

// Reference addAttackerModifiers: the attacker's Strength and Weakness
// levels rate-modify the damage the event deals.
void EntityDamageByEntityEvent::addAttackerModifiers() {
    if (!damager)
        return;
    auto* living = dynamic_cast<cursestone::entity::Living*>(damager);
    if (!living)
        return;
    if (living->hasEffect(cursestone::entity::EFF_STRENGTH)) {
        const cursestone::entity::Effect* str = living->getEffect(cursestone::entity::EFF_STRENGTH);
        setRateDamage(1.0f + 0.3f * (str->amplifier() + 1), MODIFIER_STRENGTH);
    }
    if (living->hasEffect(cursestone::entity::EFF_WEAKNESS)) {
        const cursestone::entity::Effect* weak = living->getEffect(cursestone::entity::EFF_WEAKNESS);
        float level = 1.0f - 0.2f * (weak->amplifier() + 1);
        if (level < 0.0f)
            level = 0.0f;
        setRateDamage(level, MODIFIER_WEAKNESS);
    }
}

} // namespace cursestone::event::entity
