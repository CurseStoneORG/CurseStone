// SPDX-License-Identifier: LGPL-3.0-or-later
// ChunkLoadEvent — fired after a chunk became resident in its world
// (disk load or generation, both feed the same install point). Not
// cancellable: the chunk is already needed by the caller.
#pragma once
#include "cursestone/CsExport.h"
#include "WorldEvent.h"
#include <cstdint>

namespace cursestone::event::world {

class CS_API ChunkLoadEvent : public WorldEvent {
  public:
    int32_t cx = 0, cz = 0;
    bool generated = false; // true when this residency came from the generator

    ChunkLoadEvent(cursestone::world::World* w, int32_t x, int32_t z, bool gen)
        : WorldEvent(w), cx(x), cz(z), generated(gen) {
    }

    const std::string& eventName() const override {
        static std::string n = "ChunkLoadEvent";
        return n;
    }
};

} // namespace cursestone::event::world
