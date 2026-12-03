// SPDX-License-Identifier: LGPL-3.0-or-later
// LeavesDecayEvent — natural leaves decay hook. The current build has no
// decay pass, so nothing in the core fires it yet; plugins may define,
// fire and listen to it through the same bus.
#pragma once
#include "cursestone/CsExport.h"
#include "BlockEvent.h"
#include "../Cancellable.h"
#include <cstdint>

namespace cursestone::event::block {

class CS_API LeavesDecayEvent : public BlockEvent, public Cancellable {
  public:
    int32_t blockId = 0; // the leaves block decaying (18, meta = wood type)

    LeavesDecayEvent(int32_t x, int32_t y, int32_t z, int32_t id)
        : BlockEvent(x, y, z), blockId(id) {
    }

    const std::string& eventName() const override {
        static std::string n = "LeavesDecayEvent";
        return n;
    }
};

} // namespace cursestone::event::block
