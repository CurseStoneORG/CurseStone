// SPDX-License-Identifier: LGPL-3.0-or-later
// ProjectileLaunchEvent — fired before a projectile leaves its shooter
// (the bow release path spawns the arrow after this event). Cancelling
// aborts the launch: no entity, no packets, no arrow consumption.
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

class CS_API ProjectileLaunchEvent : public Event, public Cancellable {
  public:
    cursestone::entity::Entity* shooter = nullptr;
    int32_t projectileType = 0; // protocol-84 network id (arrow = 80)

    ProjectileLaunchEvent(cursestone::entity::Entity* s, int32_t t)
        : shooter(s), projectileType(t) {
    }

    const std::string& eventName() const override {
        static std::string n = "ProjectileLaunchEvent";
        return n;
    }
};

} // namespace cursestone::event::entity
