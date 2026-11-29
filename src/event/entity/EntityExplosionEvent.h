// SPDX-License-Identifier: LGPL-3.0-or-later
// EntityExplosionEvent — fired before an Explosion applies its block and
// damage pass (TNT and every other Explosion user). Cancelling skips the
// whole explosion: no blocks, no damage, no packets.
#pragma once
#include "cursestone/CsExport.h"
#include "../Event.h"
#include "../Cancellable.h"

namespace cursestone {
namespace world {
class CS_API World;
}
}

namespace cursestone::event::entity {

class CS_API EntityExplosionEvent : public Event, public Cancellable {
  public:
    cursestone::world::World* world = nullptr;
    double x = 0.0, y = 0.0, z = 0.0;
    double power = 0.0;   // Explosion radius in blocks (vanilla TNT = 4.0)
    bool breaksBlocks = true;

    EntityExplosionEvent(cursestone::world::World* w, double px, double py, double pz,
                         double pw, bool bb)
        : world(w), x(px), y(py), z(pz), power(pw), breaksBlocks(bb) {
    }

    const std::string& eventName() const override {
        static std::string n = "EntityExplosionEvent";
        return n;
    }
};

} // namespace cursestone::event::entity
