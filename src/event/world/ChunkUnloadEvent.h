// SPDX-License-Identifier: LGPL-3.0-or-later
// ChunkUnloadEvent — fired before a resident chunk is evicted from its
// world. Cancelling keeps the chunk resident (the eviction caller moves
// on; nothing breaks).
#pragma once
#include "cursestone/CsExport.h"
#include "WorldEvent.h"
#include "../Cancellable.h"
#include <cstdint>

namespace cursestone::event::world {

class CS_API ChunkUnloadEvent : public WorldEvent, public Cancellable {
  public:
    int32_t cx = 0, cz = 0;

    ChunkUnloadEvent(cursestone::world::World* w, int32_t x, int32_t z)
        : WorldEvent(w), cx(x), cz(z) {
    }

    const std::string& eventName() const override {
        static std::string n = "ChunkUnloadEvent";
        return n;
    }
};

} // namespace cursestone::event::world
