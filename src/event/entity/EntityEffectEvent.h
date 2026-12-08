// SPDX-License-Identifier: LGPL-3.0-or-later
// EntityEffectEvent — fired before a potion effect is stored, for
// Living::addEffect (players and plugin living entities) and
// World::addMobEffect (world mobs). Cancelling drops the effect: nothing
// is stored and no client sync happens.
#pragma once
#include "cursestone/CsExport.h"
#include "../Event.h"
#include "../Cancellable.h"
#include <cstdint>

namespace cursestone {
namespace entity {
class CS_API Entity;
}
}

namespace cursestone::event::entity {

class CS_API EntityEffectEvent : public Event, public Cancellable {
  public:
    // Null for world mobs, which are records without a C++ Entity object:
    // the victim is then identified by victimEid and victimType.
    cursestone::entity::Entity* victim = nullptr;
    int64_t victimEid = 0;
    int32_t victimType = 0;
    int32_t effectId = 0;       // vanilla effect id (Speed = 1 ...)
    int32_t duration = 0;       // ticks
    int32_t amplifier = 0;

    EntityEffectEvent(cursestone::entity::Entity* v, int32_t id, int32_t dur, int32_t amp)
        : victim(v), effectId(id), duration(dur), amplifier(amp) {
    }

    EntityEffectEvent(int64_t eid, int32_t type, int32_t id, int32_t dur, int32_t amp)
        : victimEid(eid), victimType(type), effectId(id), duration(dur), amplifier(amp) {
    }

    const std::string& eventName() const override {
        static std::string n = "EntityEffectEvent";
        return n;
    }
};

} // namespace cursestone::event::entity
