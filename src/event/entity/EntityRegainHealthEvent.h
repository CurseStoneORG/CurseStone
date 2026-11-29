// SPDX-License-Identifier: LGPL-3.0-or-later
// EntityRegainHealthEvent — fired before a health regain is applied.
// Cause "regen" is the food-driven regeneration pass; "food" covers
// saturation-driven restores; "custom" anything a plugin heals.
// Cancelling keeps the previous health.
#pragma once
#include "cursestone/CsExport.h"
#include "../Event.h"
#include "../Cancellable.h"

namespace cursestone {
namespace entity {
class CS_API Entity;
}
}

namespace cursestone::event::entity {

class CS_API EntityRegainHealthEvent : public Event, public Cancellable {
  public:
    cursestone::entity::Entity* entity = nullptr;
    float amount = 0.0f;
    const char* cause = "custom";

    EntityRegainHealthEvent(cursestone::entity::Entity* e, float amt, const char* c)
        : entity(e), amount(amt), cause(c) {
    }

    const std::string& eventName() const override {
        static std::string n = "EntityRegainHealthEvent";
        return n;
    }
};

} // namespace cursestone::event::entity
