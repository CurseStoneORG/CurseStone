// SPDX-License-Identifier: LGPL-3.0-or-later
// BlockBurnEvent — a block being destroyed by fire hook. Fire spread is
// disabled in this build (vanilla trySpreadFire is deliberately skipped,
// see LiquidFlow.cpp), so nothing in the core fires it yet; plugins may
// define, fire and listen to it through the same bus.
#pragma once
#include "cursestone/CsExport.h"
#include "BlockEvent.h"
#include "../Cancellable.h"
#include <cstdint>

namespace cursestone::event::block {

class CS_API BlockBurnEvent : public BlockEvent, public Cancellable {
  public:
    int32_t blockId = 0; // the block that would burn away

    BlockBurnEvent(int32_t x, int32_t y, int32_t z, int32_t id)
        : BlockEvent(x, y, z), blockId(id) {
    }

    const std::string& eventName() const override {
        static std::string n = "BlockBurnEvent";
        return n;
    }
};

} // namespace cursestone::event::block
