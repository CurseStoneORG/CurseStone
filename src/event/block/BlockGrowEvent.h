// SPDX-License-Identifier: LGPL-3.0-or-later
// BlockGrowEvent — a crop/sapling growth hook. The current build has no
// live growth mechanic, so nothing in the core fires it yet; plugins may
// define, fire and listen to it through the same bus (custom event
// contract, see docs/plugin-api/events.md).
#pragma once
#include "cursestone/CsExport.h"
#include "BlockEvent.h"
#include "../Cancellable.h"
#include <cstdint>

namespace cursestone::event::block {

class CS_API BlockGrowEvent : public BlockEvent, public Cancellable {
  public:
    int32_t blockId = 0;
    int32_t oldMeta = 0;
    int32_t newMeta = 0;

    BlockGrowEvent(int32_t x, int32_t y, int32_t z, int32_t id, int32_t om, int32_t nm)
        : BlockEvent(x, y, z), blockId(id), oldMeta(om), newMeta(nm) {
    }

    const std::string& eventName() const override {
        static std::string n = "BlockGrowEvent";
        return n;
    }
};

} // namespace cursestone::event::block
