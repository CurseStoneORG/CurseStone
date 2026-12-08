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
// EntityEffectRemoveEvent — fired after a potion effect left an entity,
// for Living (players and plugin living entities) and for world mobs.
// Not cancellable: the effect is already gone. It fires when the effect
// timed out, was removed explicitly, or was cleared; it does not fire
// when the holder disappears (mob despawn, player quit).
#pragma once
#include "cursestone/CsExport.h"
#include "../Event.h"
#include <cstdint>
#include <string>

namespace cursestone {
namespace entity {
class CS_API Entity;
}
}

namespace cursestone::event::entity {

class CS_API EntityEffectRemoveEvent : public Event {
  public:
    // Null for world mobs, which are identified by victimEid/victimType.
    cursestone::entity::Entity* victim = nullptr;
    int64_t victimEid = 0;
    int32_t victimType = 0;
    int32_t effectId = 0;
    int32_t amplifier = 0;
    // True when the duration ran out, false for an explicit removal.
    bool expired = false;

    EntityEffectRemoveEvent(cursestone::entity::Entity* v, int32_t id, int32_t amp, bool exp)
        : victim(v), effectId(id), amplifier(amp), expired(exp) {
    }

    EntityEffectRemoveEvent(int64_t eid, int32_t type, int32_t id, int32_t amp, bool exp)
        : victimEid(eid), victimType(type), effectId(id), amplifier(amp), expired(exp) {
    }

    const std::string& eventName() const override {
        static std::string n = "EntityEffectRemoveEvent";
        return n;
    }
};

} // namespace cursestone::event::entity
