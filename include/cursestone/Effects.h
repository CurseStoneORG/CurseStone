/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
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

// Effects — the effect catalog and the validated effect factory plugins
// use together with the real-class effect surface: cursestone::entity::
// Living::addEffect / removeEffect / hasEffect / getEffect for players
// and plugin living entities, and cursestone::world::World::addMobEffect
// / removeMobEffect / clearMobEffects / mobEffects for world mobs.
//
// Vanilla ids (1..23) and every id a plugin registered through
// cs::registries::registerEffect are known here. Custom effects carry no
// built-in gameplay behavior: they are stored, synced and expire like any
// other effect, and the owning plugin implements what they do. Listen to
// cursestone::event::entity::EntityEffectEvent (application, cancellable)
// and EntityEffectRemoveEvent (expiry or removal) to drive that behavior.
#pragma once

#include "CsExport.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace cursestone {
namespace entity {
class Effect;
}
}

namespace cs {
namespace effects {

/** @brief Longest duration create() accepts, in ticks (1,000,000 seconds). */
constexpr int32_t kMaxDurationTicks = 20000000;

/** @brief Highest amplifier create() accepts; the wire carries one byte. */
constexpr int32_t kMaxAmplifier = 255;

/** @brief Catalog entry describing one effect id. */
struct EffectInfo {
    int32_t id = 0;
    std::string name;
    /** Particle tint as 0xRRGGBB; 0 for custom effects. */
    uint32_t color = 0;
    bool bad = false;
    bool instant = false;
    /** True for ids registered through cs::registries::registerEffect. */
    bool custom = false;
};

/** @brief Looks up one effect id.
 *  @param id The effect id.
 *  @param out Receives the catalog entry when the id is known.
 *  @return True when @p id is a vanilla or registered custom effect. */
CS_API bool info(int32_t id, EffectInfo& out);

/** @brief Lists every known effect: vanilla ids first, then custom ones. */
CS_API std::vector<EffectInfo> list();

/** @brief Builds an effect instance after validating it.
 *  @param id A vanilla or registered custom effect id (1..255).
 *  @param durationTicks Duration in ticks; clamped to kMaxDurationTicks.
 *  @param amplifier Zero-based level; clamped to 0..kMaxAmplifier.
 *  @return The effect, or null when @p id is unknown or
 *  @p durationTicks is not positive. */
CS_API std::shared_ptr<cursestone::entity::Effect> create(int32_t id, int32_t durationTicks,
                                                          int32_t amplifier);

} // namespace effects
} // namespace cs
