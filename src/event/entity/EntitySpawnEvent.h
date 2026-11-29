// SPDX-License-Identifier: LGPL-3.0-or-later
// EntitySpawnEvent — fired when a standing mob record is about to enter
// the world (plugin spawnMob and the per-chunk mob restore share the
// pipeline). Cancelling drops the spawn: the record is never created and
// nothing reaches the wire.
#pragma once
#include "cursestone/CsExport.h"
#include "../Event.h"
#include "../Cancellable.h"
#include <cstdint>

namespace cursestone::event::entity {

class CS_API EntitySpawnEvent : public Event, public Cancellable {
  public:
    std::string world;       // world name
    int32_t type = 0;        // protocol-84 entity network id
    double x = 0.0, y = 0.0, z = 0.0;
    // Where the spawn came from: "plugin" (spawnMob) or "chunk" (restore).
    const char* source = "plugin";

    EntitySpawnEvent(std::string w, int32_t t, double px, double py, double pz,
                     const char* src)
        : world(std::move(w)), type(t), x(px), y(py), z(pz), source(src) {
    }

    const std::string& eventName() const override {
        static std::string n = "EntitySpawnEvent";
        return n;
    }
};

} // namespace cursestone::event::entity
