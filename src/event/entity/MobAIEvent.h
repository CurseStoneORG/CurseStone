// SPDX-License-Identifier: LGPL-3.0-or-later
// MobAIEvent — fired for one world mob right before its AI pass runs
// (the goal tick). Cancelling freezes the body for the tick: no goals,
// no navigation and no actuated movement, while the physics pass still
// settles it on the terrain. Internal systems and plugins use this to
// take over a mob's behavior or park it.
#pragma once
#include "cursestone/CsExport.h"
#include "../Event.h"
#include "../Cancellable.h"
#include <cstdint>

namespace cursestone::event::entity {

class CS_API MobAIEvent : public Event, public Cancellable {
  public:
    int64_t eid = 0;     ///< Runtime id of the mob about to think.
    int32_t type = 0;    ///< Protocol-84 registry id of the mob.
    double x = 0.0, y = 0.0, z = 0.0; ///< Current feet position.

    MobAIEvent(int64_t e, int32_t t, double px, double py, double pz)
        : eid(e), type(t), x(px), y(py), z(pz) {
    }

    const std::string& eventName() const override {
        static std::string n = "MobAIEvent";
        return n;
    }
};

} // namespace cursestone::event::entity
