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

// EffectsApi — cs::effects implementation over the built-in effect
// registry (entity::Effect) and the plugin effect registry.
#include "cursestone/Effects.h"
#include "entity/Effect.h"
#include "plugin/core/PluginRegistries.h"
#include <algorithm>

namespace cs {
namespace effects {

CS_API bool info(int32_t id, EffectInfo& out) {
    if (id < 1 || id > 255)
        return false;
    const char* builtin = cursestone::entity::Effect::nameOf(static_cast<uint8_t>(id));
    if (builtin[0] != '\0') {
        const auto uid = static_cast<uint8_t>(id);
        out.id = id;
        out.name = builtin;
        out.color = cursestone::entity::Effect::colorOf(uid);
        out.bad = cursestone::entity::Effect::isBad(uid);
        out.instant = cursestone::entity::Effect::isInstant(uid);
        out.custom = false;
        return true;
    }
    const char* custom = cursestone::registry::PluginRegistries::get().effectName(id);
    if (!custom)
        return false;
    out = EffectInfo{};
    out.id = id;
    out.name = custom;
    out.custom = true;
    return true;
}

CS_API std::vector<EffectInfo> list() {
    std::vector<EffectInfo> out;
    EffectInfo entry;
    for (int32_t id = 1; id <= cursestone::entity::EFF_SATURATION; ++id)
        if (info(id, entry))
            out.push_back(entry);
    for (const auto& custom : cursestone::registry::PluginRegistries::get().customEffects())
        if (custom.first > cursestone::entity::EFF_SATURATION && info(custom.first, entry))
            out.push_back(entry);
    return out;
}

CS_API std::shared_ptr<cursestone::entity::Effect> create(int32_t id, int32_t durationTicks,
                                                          int32_t amplifier) {
    EffectInfo entry;
    if (durationTicks <= 0 || !info(id, entry))
        return nullptr;
    return std::make_shared<cursestone::entity::Effect>(
        static_cast<cursestone::entity::EffectId>(id), entry.name,
        std::min(durationTicks, kMaxDurationTicks), std::clamp(amplifier, 0, kMaxAmplifier));
}

} // namespace effects
} // namespace cs
