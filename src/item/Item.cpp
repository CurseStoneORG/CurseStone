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
#include "Item.h"
#include "entity/Entity.h"
#include "entity/EntityTypes.h"
#include <vector>
namespace cursestone::item {
// NON-OWNING storage, deliberately (same contract as Block::registry()):
// the flyweight outlives every plugin's dlclose, so a plugin-authored
// item body must never be deleted at static exit — that would call a
// destructor inside unmapped memory. Bodies leak at exit instead.
std::vector<Item*>& Item::registry() {
    static std::vector<Item*> r;
    if (r.empty())
        r.resize(65536, nullptr);
    return r;
}
void Item::registerItem(std::unique_ptr<Item> b) {
    uint16_t id = b->id();
    registry()[id] = b.release();
}
Item* Item::get(uint16_t id) {
    auto& r = registry();
    if (id >= r.size())
        return nullptr;
    return r[id];
}

// Reference Item::getModifyAttackDamage: the base damage modified by the
// weapon enchantments. Sharpness adds 0.5 per level plus one, Smite adds
// 2.5 per level against undead victims, and Bane of Arthropods adds 2.5
// per level against arthropod victims.
float Item::getModifyAttackDamage(int32_t victimNetworkId,
                                  const enchantment::EnchantmentList& ench) const {
    float rec = getAttackDamage();
    const int sharpLevel = ench.level(enchantment::ENCH_SHARPNESS);
    if (sharpLevel > 0)
        rec += 0.5f * (sharpLevel + 1);
    if (entity::isUndeadMob(victimNetworkId))
        rec += 2.5f * (float)ench.level(enchantment::ENCH_SMITE);
    else if (entity::isArthropodMob(victimNetworkId))
        rec += 2.5f * (float)ench.level(enchantment::ENCH_BANE_OF_ARTHROPODS);
    return rec;
}

float Item::getModifyAttackDamage(const cursestone::entity::Entity* target,
                                  const enchantment::EnchantmentList& ench) const {
    return getModifyAttackDamage(target ? target->networkId() : 0, ench);
}
} // namespace
