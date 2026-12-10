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
// ParticleId — the wire type ids of the 1.1.x particle registry. The id
// travels in the low 12 bits of the LevelEventPacket event field
// (evid = 0x4000 | type) and the client maps it to its own renderer; the
// values here follow the era reference server Particle::TYPE_* table,
// which the 1.1.x client name registry resolves in the same order.
// One particle per file under world/particle/: every particle type owns
// its id, payload family, and validation in its own header.
#pragma once
#include <cstdint>

namespace cursestone::world::particle {

enum ParticleId : int32_t {
    PARTICLE_BUBBLE = 1,
    PARTICLE_CRITICAL = 2,
    PARTICLE_BLOCK_FORCE_FIELD = 3,
    PARTICLE_SMOKE = 4,
    PARTICLE_EXPLODE = 5,
    PARTICLE_EVAPORATION = 6, // the white smoke puff (smoke on block break/water evaporate)
    PARTICLE_FLAME = 7,
    PARTICLE_LAVA = 8,
    PARTICLE_LARGE_SMOKE = 9,
    PARTICLE_REDSTONE = 10,
    PARTICLE_RISING_RED_DUST = 11,
    PARTICLE_ITEM_BREAK = 12,
    PARTICLE_SNOWBALL_POOF = 13,
    PARTICLE_LARGE_EXPLODE = 14,
    PARTICLE_HUGE_EXPLODE = 15,
    PARTICLE_MOB_FLAME = 16,
    PARTICLE_HEART = 17,
    PARTICLE_TERRAIN = 18,
    PARTICLE_TOWN_AURA = 19,
    PARTICLE_PORTAL = 20,
    PARTICLE_WATER_SPLASH = 21,
    PARTICLE_WATER_WAKE = 22,
    PARTICLE_DRIP_WATER = 23,
    PARTICLE_DRIP_LAVA = 24,
    PARTICLE_DUST = 25,
    PARTICLE_MOB_SPELL = 26,
    PARTICLE_MOB_SPELL_AMBIENT = 27,
    PARTICLE_MOB_SPELL_INSTANT = 28,
    PARTICLE_INK = 29,
    PARTICLE_SLIME = 30,
    PARTICLE_RAIN_SPLASH = 31,
    PARTICLE_VILLAGER_ANGRY = 32,
    PARTICLE_VILLAGER_HAPPY = 33,
    PARTICLE_ENCHANTMENT_TABLE = 34,
    PARTICLE_TRACKING_EMITTER = 35,
    PARTICLE_NOTE = 36,
    PARTICLE_WITCH_SPELL = 37,
    PARTICLE_CARROT = 38,
    // 39 is unused by the 1.1.x client registry; END_ROD skips it.
    PARTICLE_END_ROD = 40,
    PARTICLE_DRAGONS_BREATH = 41,
    PARTICLE_SPIT = 42,
    PARTICLE_TOTEM = 43,
    PARTICLE_FOOD = 44,
};

/// @brief Number of particle types the 1.1.x client registry exposes
///        (ParticleId range 1..44, with 39 unused).
constexpr int32_t kParticleTypeCount = 44;

/// @brief True when @p id is a valid 1.1.x particle type id.
inline bool isValidParticleType(int32_t id) {
    return id >= 1 && id <= kParticleTypeCount && id != 39;
}

} // namespace
