// SPDX-License-Identifier: LGPL-3.0-or-later
// EntityDespawnEvent — fired when a standing mob record leaves the
// world. Cause: "removed" (removeMob / plugin call), "death" (the death
// sequence despawn) or "chunk" (the chunk carrying the record unloaded).
#pragma once
#include "cursestone/CsExport.h"
#include "../Event.h"
#include <cstdint>

namespace cursestone::event::entity {

class CS_API EntityDespawnEvent : public Event {
  public:
    int64_t eid = 0;
    int32_t type = 0; // protocol-84 entity network id
    const char* cause = "removed";

    EntityDespawnEvent(int64_t id, int32_t t, const char* c) : eid(id), type(t), cause(c) {
    }

    const std::string& eventName() const override {
        static std::string n = "EntityDespawnEvent";
        return n;
    }
};

} // namespace cursestone::event::entity
