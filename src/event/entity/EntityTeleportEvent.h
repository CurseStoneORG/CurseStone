// SPDX-License-Identifier: LGPL-3.0-or-later
// EntityTeleportEvent — fired before a standing mob record is moved by
// moveMob. Standing mobs have no self-driven movement in this build, so
// every reposition is a teleport-shaped discontinuity; cancelling keeps
// the mob at its current position.
#pragma once
#include "cursestone/CsExport.h"
#include "../Event.h"
#include "../Cancellable.h"
#include <cstdint>

namespace cursestone::event::entity {

class CS_API EntityTeleportEvent : public Event, public Cancellable {
  public:
    int64_t eid = 0;
    int32_t type = 0;
    double fromX = 0.0, fromY = 0.0, fromZ = 0.0;
    double toX = 0.0, toY = 0.0, toZ = 0.0;

    EntityTeleportEvent(int64_t id, int32_t t, double fx, double fy, double fz, double tx,
                        double ty, double tz)
        : eid(id), type(t), fromX(fx), fromY(fy), fromZ(fz), toX(tx), toY(ty), toZ(tz) {
    }

    const std::string& eventName() const override {
        static std::string n = "EntityTeleportEvent";
        return n;
    }
};

} // namespace cursestone::event::entity
