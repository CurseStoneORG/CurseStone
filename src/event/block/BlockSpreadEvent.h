// SPDX-License-Identifier: LGPL-3.0-or-later
// BlockSpreadEvent — fired before a liquid dynamic cell spreads into a
// neighbour (the vanilla _trySpreadTo port). Cancelling skips that one
// spread; the liquid still flows elsewhere.
#pragma once
#include "cursestone/CsExport.h"
#include "BlockEvent.h"
#include "../Cancellable.h"
#include <cstdint>

namespace cursestone::event::block {

class CS_API BlockSpreadEvent : public BlockEvent, public Cancellable {
  public:
    int32_t sourceX = 0, sourceY = 0, sourceZ = 0;
    int32_t blockId = 0;    // the liquid entering the target cell
    int32_t newMeta = 0;    // flow level written there

    BlockSpreadEvent(int32_t sx, int32_t sy, int32_t sz, int32_t tx, int32_t ty, int32_t tz,
                     int32_t id, int32_t meta)
        : BlockEvent(tx, ty, tz), sourceX(sx), sourceY(sy), sourceZ(sz), blockId(id),
          newMeta(meta) {
    }

    const std::string& eventName() const override {
        static std::string n = "BlockSpreadEvent";
        return n;
    }
};

} // namespace cursestone::event::block
