// SPDX-License-Identifier: LGPL-3.0-or-later
// ProjectileHitEvent — fired when a flying arrow's swept step touches a
// victim, right before the damage pipeline runs. Cancelling ends the
// flight without damage: the arrow is taken out of the air cleanly.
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

class CS_API ProjectileHitEvent : public Event, public Cancellable {
  public:
    cursestone::entity::Entity* victim = nullptr; // the player hit
    int64_t shooterEid = 0;
    double x = 0.0, y = 0.0, z = 0.0;             // contact point
    float damage = 0.0f;

    ProjectileHitEvent(cursestone::entity::Entity* v, int64_t shooter, double px, double py,
                       double pz, float dmg)
        : victim(v), shooterEid(shooter), x(px), y(py), z(pz), damage(dmg) {
    }

    const std::string& eventName() const override {
        static std::string n = "ProjectileHitEvent";
        return n;
    }
};

} // namespace cursestone::event::entity
