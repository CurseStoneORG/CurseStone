// SPDX-License-Identifier: LGPL-3.0-or-later
// ChunkPopulateEvent — fired after a generator finished the populate
// pass for a chunk (features placed, terrain_populated set). Not
// cancellable: the work already happened on the worker thread.
#pragma once
#include "cursestone/CsExport.h"
#include "WorldEvent.h"
#include <cstdint>

namespace cursestone::event::world {

class CS_API ChunkPopulateEvent : public WorldEvent {
  public:
    int32_t cx = 0, cz = 0;

    ChunkPopulateEvent(cursestone::world::World* w, int32_t x, int32_t z)
        : WorldEvent(w), cx(x), cz(z) {
    }

    const std::string& eventName() const override {
        static std::string n = "ChunkPopulateEvent";
        return n;
    }
};

} // namespace cursestone::event::world
