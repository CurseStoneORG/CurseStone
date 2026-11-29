// SPDX-License-Identifier: LGPL-3.0-or-later
// EntityEffectEvent — fired before Living::addEffect stores a potion
// effect (players and mobs take the same pipeline). Cancelling drops the
// effect: nothing is stored and no client sync happens.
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
    cursestone::entity::Entity* victim = nullptr;
    int32_t effectId = 0;       // vanilla effect id (Speed = 1 ...)
    int32_t duration = 0;       // ticks
    int32_t amplifier = 0;

    EntityEffectEvent(cursestone::entity::Entity* v, int32_t id, int32_t dur, int32_t amp)
        : victim(v), effectId(id), duration(dur), amplifier(amp) {
    }

    const std::string& eventName() const override {
        static std::string n = "EntityEffectEvent";
        return n;
    }
};

} // namespace cursestone::event::entity
